// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface.h"

#include "manager.h"
#include "server.h"
#include "window.h"

#include <xwayland-shell-v1-server.h>

namespace bridge::x11
{
XSurface::XSurface(wl_resource *resource, Server &server, Surface &surface)
    : m_server(server), m_surface(surface), m_resource(resource)
{
    surface.setRole(this);
}

void XSurface::bind(wl_client *client, uint32_t id, Server &server)
{
    static const struct xwayland_surface_v1_interface surfaceCalls = {
        .set_serial = on<&XSurface::set_serial>,
        .destroy = letGo,
    };
    static const struct xwayland_shell_v1_interface shellCalls = {
        .destroy = letGo,
        .get_xwayland_surface = [](wl_client *owner, wl_resource *shell, uint32_t child, wl_resource *resource) {
            Surface *surface = from<Surface>(resource);
            if (!surface || surface->role() || !surface->take(RoleKind::Xwayland)) {
                wl_resource_post_error(shell, XWAYLAND_SHELL_V1_ERROR_ROLE, "the surface already has a role");
                return;
            }
            wl_resource *made = makePlain(owner, xwayland_surface_v1_interface, &surfaceCalls, 1, child, nullptr, [](wl_resource *gone) {
                if (auto *role = from<XSurface>(gone)) {
                    role->m_resource = nullptr;
                }
            });
            if (made) {
                wl_resource_set_user_data(made, new XSurface(made, *from<Server>(shell), *surface));
            }
        },
    };
    makePlain(client, xwayland_shell_v1_interface, &shellCalls, 1, id, &server);
}

void XSurface::set_serial(uint32_t lo, uint32_t hi)
{
    const uint64_t value = (uint64_t{hi} << 32) | lo;
    if (!value) {
        wl_resource_post_error(m_resource, XWAYLAND_SURFACE_V1_ERROR_INVALID_SERIAL, "the serial is zero");
    } else if (m_pending || m_serial) {
        wl_resource_post_error(m_resource, XWAYLAND_SURFACE_V1_ERROR_ALREADY_ASSOCIATED, "the surface already has a serial");
    } else {
        m_pending = value;
    }
}

bool XSurface::mayCommit(bool)
{
    if (m_pending) {
        m_serial = std::exchange(m_pending, 0);
        if (auto *manager = m_server.manager()) {
            manager->associate(*this);
        }
    }
    return true;
}

void XSurface::applied()
{
    if (m_window) {
        m_window->painted();
    }
}

bool XSurface::waits() const
{
    return !m_window || !m_window->configured();
}

bool XSurface::hidden() const
{
    return !m_window || m_window->hidden();
}

void XSurface::surfaceGone()
{
    if (m_resource) {
        wl_resource_set_user_data(m_resource, nullptr);
    }
    if (auto *manager = m_server.manager()) {
        manager->disassociate(*this);
    }
    delete this;
}

uint32_t XSurface::window() const
{
    return m_window ? m_window->window() : 0;
}

uint32_t XSurface::root(uint32_t node) const
{
    return m_window && m_window->root() ? m_window->root() : node;
}

void XSurface::paired(Window *window)
{
    m_window = window;
}
}
