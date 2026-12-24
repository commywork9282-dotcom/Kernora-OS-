// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../surface.h"

namespace bridge::x11
{
class Server;
class Window;

class XSurface final : public Role
{
public:
    static void bind(wl_client *client, uint32_t id, Server &server);
    XSurface(wl_resource *resource, Server &server, Surface &surface);

    void set_serial(uint32_t lo, uint32_t hi);
    bool mayCommit(bool content) override;
    void applied() override;
    bool waits() const override;
    bool hidden() const override;
    void surfaceGone() override;
    uint32_t window() const override;
    uint32_t root(uint32_t node) const override;
    void paired(Window *window);
    uint64_t serial() const { return m_serial; }
    Surface &surface() const { return m_surface; }

private:
    Server &m_server;
    Surface &m_surface;
    wl_resource *m_resource;
    Window *m_window = nullptr;
    uint64_t m_pending = 0;
    uint64_t m_serial = 0;
};
}
