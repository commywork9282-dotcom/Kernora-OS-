// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server.h"

#include "../bridge.h"
#include "manager.h"
#include "surface.h"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xwayland-shell-v1-server.h>

namespace bridge::x11
{
namespace
{
bool pair(std::array<kdp::UniqueFd, 2> &out)
{
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) < 0) {
        return false;
    }
    out = {kdp::UniqueFd(ends[0]), kdp::UniqueFd(ends[1])};
    return true;
}

void remove(wl_event_source *&source)
{
    if (source) {
        wl_event_source_remove(std::exchange(source, nullptr));
    }
}

bool inherit(int fd)
{
    return fcntl(fd, F_SETFD, 0) == 0;
}
}

Server::Server(Bridge &bridge) : m_bridge(bridge)
{
    m_watch.listener.notify = disconnected;
    m_watch.server = this;
}

Server::~Server()
{
    stop();
    cleanup();
    if (m_child > 0) {
        while (waitpid(m_child, nullptr, 0) < 0 && errno == EINTR) {
        }
    }
    if (m_global) {
        wl_global_destroy(m_global);
    }
    for (auto &source : m_incoming) {
        remove(source);
    }
    remove(m_timer);
}

bool Server::prepare()
{
    if (!m_display.reserve()) {
        return false;
    }
    m_global = wl_global_create(m_bridge.wayland(), &xwayland_shell_v1_interface, 1, this, bind);
    m_timer = wl_event_loop_add_timer(m_bridge.loop(), timer, this);
    if (!m_global || !m_timer) {
        return false;
    }
    outputsChanged();
    listen();
    return m_incoming[0] && m_incoming[1];
}

void Server::bind(wl_client *client, void *data, uint32_t, uint32_t id)
{
    auto &server = *static_cast<Server *>(data);
    if (!server.owns(client)) {
        wl_client_post_implementation_error(client, "xwayland_shell_v1 is private");
        return;
    }
    XSurface::bind(client, id, server);
}

void Server::listen()
{
    for (size_t i = 0; i < m_incoming.size(); ++i) {
        if (!m_incoming[i]) {
            m_incoming[i] = wl_event_loop_add_fd(m_bridge.loop(), m_display.sockets[i].get(), WL_EVENT_READABLE, incoming, this);
        }
    }
}

int Server::incoming(int, uint32_t, void *data)
{
    static_cast<Server *>(data)->launch();
    return 0;
}

void Server::launch()
{
    if (m_child > 0) {
        return;
    }
    for (auto &source : m_incoming) {
        remove(source);
    }
    int ready[2];
    std::array<kdp::UniqueFd, 2> wayland;
    std::array<kdp::UniqueFd, 2> wm;
    if (!pair(wayland) || !pair(wm) || pipe2(ready, O_CLOEXEC | O_NONBLOCK) < 0) {
        wl_event_source_timer_update(m_timer, 500);
        return;
    }
    m_ready = kdp::UniqueFd(ready[0]);
    kdp::UniqueFd signal(ready[1]);
    const std::string waylandArg = std::to_string(wayland[1].get());
    const std::string wmArg = std::to_string(wm[1].get());
    const std::string readyArg = std::to_string(signal.get());
    const std::string pathArg = std::to_string(m_display.sockets[0].get());
    const std::string abstractArg = std::to_string(m_display.sockets[1].get());
    const std::string displayArg = m_display.name();
    const pid_t parent = getpid();
    m_child = fork();
    if (m_child == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        std::signal(SIGPIPE, SIG_DFL);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent || !inherit(wayland[1].get()) || !inherit(wm[1].get()) || !inherit(signal.get())
            || !inherit(m_display.sockets[0].get()) || !inherit(m_display.sockets[1].get())) {
            _exit(126);
        }
        setenv("WAYLAND_SOCKET", waylandArg.c_str(), 1);
        execlp("Xwayland", "Xwayland", displayArg.c_str(), "-rootless", "-nolisten", "tcp", "-auth",
               m_display.authority().c_str(), "-listenfd", pathArg.c_str(), "-listenfd", abstractArg.c_str(), "-wm",
               wmArg.c_str(), "-displayfd", readyArg.c_str(), "-terminate", static_cast<char *>(nullptr));
        _exit(127);
    }
    if (m_child < 0) {
        cleanup();
        wl_event_source_timer_update(m_timer, 500);
        return;
    }
    m_pidfd = kdp::UniqueFd(static_cast<int>(syscall(SYS_pidfd_open, m_child, 0)));
    if (m_pidfd) {
        m_exit = wl_event_loop_add_fd(m_bridge.loop(), m_pidfd.get(), WL_EVENT_READABLE, exited, this);
    }
    m_client = m_bridge.connectXwayland(wayland[0].get());
    if (!m_client) {
        stop();
        return;
    }
    wayland[0].release();
    wl_client_add_destroy_listener(m_client, &m_watch.listener);
    m_wm = std::move(wm[0]);
    m_starting = wl_event_loop_add_fd(m_bridge.loop(), m_ready.get(), WL_EVENT_READABLE, started, this);
    if (!m_starting) {
        stop();
    }
    wl_event_source_timer_update(m_timer, 5000);
}

int Server::started(int fd, uint32_t, void *data)
{
    auto &server = *static_cast<Server *>(data);
    char bytes[32];
    const ssize_t count = read(fd, bytes, sizeof(bytes));
    if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
        return 0;
    }
    const std::string expected = std::to_string(server.m_display.number()) + "\n";
    if (count > 0) {
        server.m_readyText.append(bytes, static_cast<size_t>(count));
        if (server.m_readyText.size() < expected.size() && expected.starts_with(server.m_readyText)) {
            return 0;
        }
    }
    remove(server.m_starting);
    server.m_ready = {};
    if (count <= 0 || server.m_readyText != expected || !server.m_client) {
        server.stop();
        return 0;
    }
    server.m_manager = Manager::create(server, Client::of(server.m_client), std::move(server.m_wm));
    if (!server.m_manager) {
        server.stop();
    } else {
        wl_event_source_timer_update(server.m_timer, server.m_exit ? 0 : 250);
        server.m_manager->surfacesReady();
    }
    return 0;
}

void Server::disconnected(wl_listener *listener, void *)
{
    auto &server = *reinterpret_cast<ClientWatch *>(listener)->server;
    server.m_client = nullptr;
    wl_list_remove(&listener->link);
    server.stop();
}

int Server::timer(void *data)
{
    auto &server = *static_cast<Server *>(data);
    if (server.m_child > 0) {
        if (!server.m_manager) {
            server.stop();
        }
        if (!server.m_exit) {
            exited(-1, 0, data);
            if (server.m_child > 0) {
                wl_event_source_timer_update(server.m_timer, 250);
            }
        }
    } else {
        server.listen();
    }
    return 0;
}

int Server::exited(int, uint32_t, void *data)
{
    auto &server = *static_cast<Server *>(data);
    const pid_t pid = server.m_child;
    if (pid > 0 && waitpid(pid, nullptr, WNOHANG) == pid) {
        server.ended(pid);
    }
    return 0;
}

void Server::stop()
{
    if (m_child > 0) {
        kill(m_child, SIGKILL);
    }
}

void Server::ended(pid_t child)
{
    if (child == m_child) {
        m_child = -1;
        cleanup();
        wl_event_source_timer_update(m_timer, 100);
    }
}

void Server::cleanup()
{
    if (m_client) {
        wl_client_destroy(m_client);
    }
    m_manager.reset();
    remove(m_starting);
    remove(m_exit);
    m_pidfd = {};
    m_ready = {};
    m_readyText.clear();
    m_wm = {};
}

void Server::flush()
{
    if (m_manager && !m_manager->dispatch()) {
        stop();
    }
}

float Server::scale() const
{
    return m_scale;
}

void Server::outputsChanged()
{
    const float before = m_scale;
    m_scale = m_bridge.screens().outputs().empty() ? 1.f : 0.f;
    for (const auto &output : m_bridge.screens().outputs()) {
        m_scale = std::max(m_scale, output->screen().scale);
    }
    if (m_client && m_scale != before) {
        for (const auto &output : m_bridge.screens().outputs()) {
            output->describeClient(m_client);
        }
        if (m_manager) {
            m_manager->rescale();
        }
    }
    if (m_manager) {
        m_manager->outputsChanged();
    }
}
}
