// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display.h"

#include <memory>
#include <wayland-server.h>

namespace bridge
{
class Bridge;
namespace x11
{
class Manager;

class Server
{
public:
    explicit Server(Bridge &bridge);
    ~Server();
    bool prepare();
    void ended(pid_t child);
    void flush();
    void outputsChanged();
    bool owns(const wl_client *client) const { return client == m_client; }
    float scale() const;
    const Display &display() const { return m_display; }
    Manager *manager() const { return m_manager.get(); }
    wl_client *client() const { return m_client; }

private:
    struct ClientWatch {
        wl_listener listener;
        Server *server;
    };
    static void bind(wl_client *client, void *data, uint32_t version, uint32_t id);
    static void disconnected(wl_listener *listener, void *data);
    static int incoming(int fd, uint32_t mask, void *data);
    static int started(int fd, uint32_t mask, void *data);
    static int timer(void *data);
    static int exited(int fd, uint32_t mask, void *data);
    void listen();
    void launch();
    void stop();
    void cleanup();

    Bridge &m_bridge;
    Display m_display;
    wl_global *m_global = nullptr;
    std::array<wl_event_source *, 2> m_incoming{};
    wl_event_source *m_starting = nullptr;
    wl_event_source *m_timer = nullptr;
    wl_event_source *m_exit = nullptr;
    kdp::UniqueFd m_pidfd;
    kdp::UniqueFd m_ready;
    std::string m_readyText;
    kdp::UniqueFd m_wm;
    wl_client *m_client = nullptr;
    ClientWatch m_watch{};
    std::unique_ptr<Manager> m_manager;
    pid_t m_child = -1;
    float m_scale = 1;
};
}
}
