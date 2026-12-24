// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "session_lock.h"

#include "bridge.h"
#include "../lock/ipc.h"

#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace bridge
{
namespace
{
using namespace std::chrono_literals;

class SessionLock final : private kdp::LockEvents
{
public:
    SessionLock(Bridge &bridge, kdp::Display &engine, std::string_view program)
        : m_bridge(bridge)
        , m_engine(engine)
        , m_program(program)
    {
        wl_display_add_destroy_listener(bridge.wayland(), &m_displayGone.listener);
        m_restart = wl_event_loop_add_timer(bridge.loop(), restart, this);
    }

    ~SessionLock() override
    {
        if (m_restart) {
            wl_event_source_remove(m_restart);
        }
        closeHelper();
        m_engine.destroy(m_id);
    }

    bool start()
    {
        m_id = m_engine.allocate_id(kdp::ObjectType::lock);
        m_engine.listen(m_id, static_cast<kdp::LockEvents *>(this));
        kdp::connection::get_lock(m_engine.channel(), Client::home, m_id);
        return m_restart && m_engine.roundtrip(5s) && launch();
    }

    bool greets(const wl_client *client) const
    {
        return client && client == m_greeter;
    }

    bool introduce(kdp::UniqueFd &socket)
    {
        if (!m_attaching) {
            return false;
        }
        kdp::lock::attach(m_engine.channel(), m_id, std::move(socket));
        m_attached = true;
        return true;
    }

    static SessionLock *find(wl_display *display)
    {
        auto *listener = wl_display_get_destroy_listener(display, displayGone);
        return listener ? reinterpret_cast<Link *>(listener)->owner : nullptr;
    }

private:
    struct Link {
        wl_listener listener;
        SessionLock *owner;
    };

    static void displayGone(wl_listener *listener, void *)
    {
        delete reinterpret_cast<Link *>(listener)->owner;
    }

    static void greeterGone(wl_listener *listener, void *)
    {
        reinterpret_cast<Link *>(listener)->owner->m_greeter = nullptr;
        wl_list_remove(&listener->link);
    }

    static int restart(void *data)
    {
        auto &lock = *static_cast<SessionLock *>(data);
        if (lock.m_process > 0) {
            if (waitpid(lock.m_process, nullptr, WNOHANG) == 0) {
                wl_event_source_timer_update(lock.m_restart, 250);
                return 0;
            }
            lock.m_process = -1;
        }
        if (!lock.launch()) {
            wl_event_source_timer_update(lock.m_restart, 1000);
        }
        return 0;
    }

    bool launch()
    {
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) != 0) {
            return false;
        }
        kdp::UniqueFd ours(pair[0]);
        kdp::UniqueFd theirs(pair[1]);
        const std::string fd = std::to_string(theirs.get());
        const pid_t parent = getpid();
        m_process = fork();
        if (m_process == 0) {
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            if (getppid() != parent || setsid() < 0 || fcntl(theirs.get(), F_SETFD, 0) < 0) {
                _exit(69);
            }
            sigset_t mask;
            sigemptyset(&mask);
            sigprocmask(SIG_SETMASK, &mask, nullptr);
            setenv("WAYLAND_DISPLAY", m_bridge.name().c_str(), 1);
            unsetenv("WAYLAND_SOCKET");
            unsetenv("KDP_SOCKET");
            execl(m_program.c_str(), m_program.c_str(), fd.c_str(), nullptr);
            _exit(69);
        }
        if (m_process < 0) {
            return false;
        }
        m_socket = std::move(ours);
        m_source = wl_event_loop_add_fd(m_bridge.loop(), m_socket.get(), WL_EVENT_READABLE, ready, this);
        if (!m_source || !sendState()) {
            failed();
        }
        return true;
    }

    bool sendState()
    {
        return !m_socket || session_lock::send(m_socket.get(), static_cast<char>('0' + m_state));
    }

    void state(uint32_t value) override
    {
        m_state = value;
        if (!value) {
            m_unlockPending = false;
        }
        if (!sendState()) {
            failed();
        }
    }

    static int ready(int, uint32_t mask, void *data)
    {
        auto &lock = *static_cast<SessionLock *>(data);
        if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
            lock.failed();
            return 0;
        }
        const auto request = session_lock::receive(lock.m_socket.get());
        switch (request.type) {
        case '+':
            if (!lock.m_state) {
                kdp::lock::begin(lock.m_engine.channel(), lock.m_id);
            }
            break;
        case '-':
            if (lock.m_state == 2 && lock.m_greeterAttached && !lock.m_unlockPending) {
                lock.m_unlockPending = true;
                kdp::lock::end(lock.m_engine.channel(), lock.m_id);
            }
            break;
        case 'g':
            if (!lock.openGreeter()) {
                lock.failed();
            }
            break;
        default:
            lock.failed();
            break;
        }
        if (!lock.m_engine.flush()) {
            lock.m_bridge.stop(1);
        }
        return 0;
    }

    bool openGreeter()
    {
        if ((!m_state && !m_engine.roundtrip(5s)) || !m_state || m_unlockPending) {
            return false;
        }
        closeGreeter();
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) {
            return false;
        }
        kdp::UniqueFd ours(pair[0]);
        kdp::UniqueFd theirs(pair[1]);
        m_attaching = true;
        m_attached = false;
        m_greeter = wl_client_create(m_bridge.wayland(), ours.get());
        m_attaching = false;
        if (!m_greeter) {
            return false;
        }
        ours.release();
        wl_client_add_destroy_listener(m_greeter, &m_greeterGone.listener);
        m_greeterAttached = m_attached && m_engine.flush();
        return m_greeterAttached && m_socket && session_lock::send(m_socket.get(), 'g', theirs.get());
    }

    void closeGreeter()
    {
        if (m_greeter) {
            wl_client_destroy(m_greeter);
        }
        m_greeterAttached = false;
    }

    void closeHelper()
    {
        closeGreeter();
        if (m_source) {
            wl_event_source_remove(std::exchange(m_source, nullptr));
        }
        m_socket.reset();
        if (m_process > 0) {
            kill(m_process, SIGTERM);
        }
    }

    void failed()
    {
        closeHelper();
        if (m_restart) {
            wl_event_source_timer_update(m_restart, 250);
        }
    }

    Bridge &m_bridge;
    kdp::Display &m_engine;
    std::string m_program;
    Link m_displayGone{{{}, displayGone}, this};
    Link m_greeterGone{{{}, greeterGone}, this};
    uint32_t m_id = 0;
    uint32_t m_state = 0;
    kdp::UniqueFd m_socket;
    wl_client *m_greeter = nullptr;
    wl_event_source *m_source = nullptr;
    wl_event_source *m_restart = nullptr;
    pid_t m_process = -1;
    bool m_attaching = false;
    bool m_attached = false;
    bool m_greeterAttached = false;
    bool m_unlockPending = false;
};
}

bool startSessionLock(Bridge &bridge, kdp::Display &engine, std::string_view program)
{
    if (program.empty()) {
        program = KDP_LOCK_PATH;
        if (access(KDP_LOCK_PATH, X_OK) != 0) {
            return std::getenv("KDP_RECORD_LOCK") == nullptr;
        }
    }
    auto *locker = new SessionLock(bridge, engine, program);
    return locker->start();
}

bool isGreeter(wl_display *display, const wl_client *client)
{
    const auto *lock = SessionLock::find(display);
    return lock && lock->greets(client);
}

bool introduceGreeter(wl_display *display, kdp::UniqueFd &socket)
{
    auto *lock = SessionLock::find(display);
    return lock && lock->introduce(socket);
}
}
