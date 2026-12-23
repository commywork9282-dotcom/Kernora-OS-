// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sandbox.h"

#include "bridge.h"
#include "resource.h"

#include <cerrno>
#include <fcntl.h>
#include <optional>
#include <security-context-v1-server.h>
#include <sys/socket.h>
#include <utility>

namespace bridge
{
namespace
{
constexpr size_t mostSockets = 64;
constexpr size_t longestApplication = 255;
constexpr int mostArrivals = 16;

bool has(int fd, int option, int wanted)
{
    int value = 0;
    socklen_t length = sizeof(value);
    return getsockopt(fd, SOL_SOCKET, option, &value, &length) == 0 && value == wanted;
}

bool listens(int fd)
{
    return has(fd, SO_DOMAIN, AF_UNIX) && has(fd, SO_TYPE, SOCK_STREAM) && has(fd, SO_ACCEPTCONN, 1);
}

bool stopsWaiting(int fd)
{
    const int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

bool names(const std::string &application)
{
    return !application.empty() && application.size() <= longestApplication && application.find('/') == std::string::npos;
}

class Context
{
public:
    Context(wl_resource *resource, Sandboxes &sandboxes, kdp::UniqueFd listening, kdp::UniqueFd closing)
        : m_resource(resource)
        , m_sandboxes(sandboxes)
        , m_listening(std::move(listening))
        , m_closing(std::move(closing))
    {
    }

    void setEngine(const char *engine)
    {
        set(m_engine, engine);
    }
    void setApplication(const char *application)
    {
        if (set(m_application, application) && !names(*m_application)) {
            wl_resource_post_error(m_resource, WP_SECURITY_CONTEXT_V1_ERROR_INVALID_METADATA, "this is not the name of an application");
        }
    }
    void setInstance(const char *instance)
    {
        set(m_instance, instance);
    }
    void commit()
    {
        if (!open()) {
            return;
        }
        if (!m_application || !m_engine || m_engine->empty()) {
            wl_resource_post_error(m_resource, WP_SECURITY_CONTEXT_V1_ERROR_INVALID_METADATA, "the application or the sandbox engine is missing");
            return;
        }
        m_committed = true;
        m_sandboxes.open(std::move(m_listening), std::move(m_closing), *m_application);
    }

private:
    bool open()
    {
        if (m_committed) {
            wl_resource_post_error(m_resource, WP_SECURITY_CONTEXT_V1_ERROR_ALREADY_USED, "the context is already committed");
        }
        return !m_committed;
    }
    bool set(std::optional<std::string> &property, const char *value)
    {
        if (!open()) {
            return false;
        }
        if (property) {
            wl_resource_post_error(m_resource, WP_SECURITY_CONTEXT_V1_ERROR_ALREADY_SET, "this was already told");
            return false;
        }
        property = value;
        return true;
    }

    wl_resource *m_resource;
    Sandboxes &m_sandboxes;
    kdp::UniqueFd m_listening;
    kdp::UniqueFd m_closing;
    std::optional<std::string> m_engine;
    std::optional<std::string> m_application;
    std::optional<std::string> m_instance;
    bool m_committed = false;
};

void createListener(wl_client *client, wl_resource *manager, uint32_t id, int listenFd, int closeFd)
{
    kdp::UniqueFd listening(listenFd);
    kdp::UniqueFd closing(closeFd);
    if (!listens(listening.get()) || !stopsWaiting(listening.get())) {
        wl_resource_post_error(manager, WP_SECURITY_CONTEXT_MANAGER_V1_ERROR_INVALID_LISTEN_FD, "this is not a listening stream socket");
        return;
    }
    static const struct wp_security_context_v1_interface calls{
        .destroy = letGo,
        .set_sandbox_engine = on<&Context::setEngine>,
        .set_app_id = on<&Context::setApplication>,
        .set_instance_id = on<&Context::setInstance>,
        .commit = on<&Context::commit>,
    };
    make<Context>(client, wp_security_context_v1_interface, &calls, wl_resource_get_version(manager), id, *from<Sandboxes>(manager), std::move(listening), std::move(closing));
}
}

class Sandboxes::Socket
{
public:
    Socket(Sandboxes &sandboxes, kdp::UniqueFd listening, kdp::UniqueFd closing, const std::string &application)
        : m_sandboxes(sandboxes)
        , m_listening(std::move(listening))
        , m_closing(std::move(closing))
        , m_application(application)
        , m_arrivals(wl_event_loop_add_fd(sandboxes.m_bridge.loop(), m_listening.get(), WL_EVENT_READABLE, arrived, this))
        , m_end(wl_event_loop_add_fd(sandboxes.m_bridge.loop(), m_closing.get(), WL_EVENT_READABLE, ended, this))
    {
    }
    ~Socket()
    {
        for (wl_event_source *source : {m_arrivals, m_end}) {
            if (source) {
                wl_event_source_remove(source);
            }
        }
    }
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;

    bool works() const
    {
        return m_arrivals && m_end;
    }

private:
    static int arrived(int, uint32_t mask, void *data)
    {
        auto &socket = *static_cast<Socket *>(data);
        if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
            return ended(0, mask, data);
        }
        for (int count = 0; count != mostArrivals; ++count) {
            kdp::UniqueFd program(accept4(socket.m_listening.get(), nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
            if (!program) {
                break;
            }
            socket.m_sandboxes.m_bridge.connectSandboxed(std::move(program), socket.m_application);
        }
        return 0;
    }
    static int ended(int, uint32_t, void *data)
    {
        auto *socket = static_cast<Socket *>(data);
        std::erase_if(socket->m_sandboxes.m_sockets, [socket](const std::unique_ptr<Socket> &one) { return one.get() == socket; });
        return 0;
    }

    Sandboxes &m_sandboxes;
    kdp::UniqueFd m_listening;
    kdp::UniqueFd m_closing;
    std::string m_application;
    wl_event_source *m_arrivals;
    wl_event_source *m_end;
};

Sandboxes::Sandboxes(Bridge &bridge)
    : m_bridge(bridge)
{
}

Sandboxes::~Sandboxes() = default;

void Sandboxes::announce(wl_display *display)
{
    static const struct wp_security_context_manager_v1_interface calls{
        .destroy = letGo,
        .create_listener = createListener,
    };
    wl_global_create(display, &wp_security_context_manager_v1_interface, 1, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, wp_security_context_manager_v1_interface, &calls, static_cast<int>(version), id, data);
    });
}

void Sandboxes::open(kdp::UniqueFd listening, kdp::UniqueFd closing, const std::string &application)
{
    if (m_sockets.size() == mostSockets) {
        return;
    }
    auto socket = std::make_unique<Socket>(*this, std::move(listening), std::move(closing), application);
    if (socket->works()) {
        m_sockets.push_back(std::move(socket));
    }
}

void Sandboxes::clear()
{
    m_sockets.clear();
}
}
