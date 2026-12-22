// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "toplevel_drag.h"

#include "seat.h"
#include "shell.h"
#include "surface.h"
#include "xdg-toplevel-drag-v1-server.h"

namespace bridge
{
ToplevelDrag::ToplevelDrag(wl_resource *resource, DragSource &source)
    : Linked(this)
    , m_resource(resource)
    , m_source(&source)
{
}

void ToplevelDrag::destroy()
{
    if (!m_ended) {
        wl_resource_post_error(m_resource, XDG_TOPLEVEL_DRAG_V1_ERROR_ONGOING_DRAG, "the drag has not ended");
        return;
    }
    wl_resource_destroy(m_resource);
}

void ToplevelDrag::attach(wl_resource *toplevel, int32_t x, int32_t y)
{
    if (m_ended) {
        return;
    }
    if (m_surface && m_surface->role() && (!m_started || m_surface->client().seat().drag().attached(*m_surface.get()))) {
        wl_resource_post_error(m_resource, XDG_TOPLEVEL_DRAG_V1_ERROR_TOPLEVEL_ATTACHED, "a toplevel is already attached");
        return;
    }
    auto *shell = ShellSurface::fromToplevel(toplevel);
    m_surface = shell ? shell->surface() : Link<Surface>();
    m_x = x;
    m_y = y;
    started();
}

void ToplevelDrag::started()
{
    if (m_source && m_surface) {
        m_started = m_surface->client().seat().drag().attach(*m_source, *m_surface.get(), m_x, m_y);
    }
}

void ToplevelDrag::ended()
{
    m_surface = {};
    m_ended = true;
}

void ToplevelDrag::sourceGone()
{
    m_source = nullptr;
    ended();
}

namespace
{
const struct xdg_toplevel_drag_v1_interface dragCalls{
    .destroy = on<&ToplevelDrag::destroy>,
    .attach = on<&ToplevelDrag::attach>,
};

const struct xdg_toplevel_drag_manager_v1_interface calls{
    .destroy = letGo,
    .get_xdg_toplevel_drag = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *resource) {
        if (auto *source = dragSourceForToplevel(resource)) {
            if (auto *drag = make<ToplevelDrag>(client, xdg_toplevel_drag_v1_interface, &dragCalls, 1, id, *source)) {
                assignToplevelDrag(resource, *drag);
            }
        } else {
            wl_resource_post_error(manager, XDG_TOPLEVEL_DRAG_MANAGER_V1_ERROR_INVALID_SOURCE, "the source cannot attach a toplevel");
        }
    },
};
}

void announceToplevelDrag(wl_display *display)
{
    wl_global_create(display, &xdg_toplevel_drag_manager_v1_interface, 1, nullptr,
        [](wl_client *client, void *, uint32_t, uint32_t id) {
            makePlain(client, xdg_toplevel_drag_manager_v1_interface, &calls, 1, id);
        });
}
}
