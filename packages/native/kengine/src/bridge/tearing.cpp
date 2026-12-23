// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tearing.h"

#include "resource.h"

#include <tearing-control-v1-server.h>
#include <wayland-server-core.h>

namespace bridge
{
namespace
{
void setHint(wl_client *, wl_resource *, uint32_t)
{
}

class Tearing
{
public:
    Tearing(wl_resource *resource, wl_resource *surface)
        : m_resource(resource)
    {
        m_surface.notify = surfaceGone;
        wl_resource_add_destroy_listener(surface, &m_surface);
    }
    ~Tearing()
    {
        wl_list_remove(&m_surface.link);
    }
    static void surfaceGone(wl_listener *listener, void *)
    {
        wl_list_remove(&listener->link);
        wl_list_init(&listener->link);
    }

    wl_resource *m_resource;
    wl_listener m_surface{};
};

void getTearing(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface)
{
    if (wl_resource_get_destroy_listener(surface, Tearing::surfaceGone)) {
        wl_resource_post_error(manager, WP_TEARING_CONTROL_MANAGER_V1_ERROR_TEARING_CONTROL_EXISTS, "the surface has a tearing control object");
        return;
    }
    static const struct wp_tearing_control_v1_interface calls{setHint, letGo};
    make<Tearing>(client, wp_tearing_control_v1_interface, &calls, wl_resource_get_version(manager), id, surface);
}
}

void announceTearing(wl_display *display)
{
    static const struct wp_tearing_control_manager_v1_interface calls{letGo, getTearing};
    wl_global_create(display, &wp_tearing_control_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, wp_tearing_control_manager_v1_interface, &calls, static_cast<int>(version), id);
    });
}
}
