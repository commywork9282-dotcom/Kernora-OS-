// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "content_type.h"

#include "resource.h"

#include <content-type-v1-server.h>
#include <wayland-server-core.h>

namespace bridge
{
namespace
{
void setContentType(wl_client *, wl_resource *, uint32_t)
{
}

class ContentType
{
public:
    ContentType(wl_resource *resource, wl_resource *surface)
        : m_resource(resource)
    {
        m_surface.notify = surfaceGone;
        wl_resource_add_destroy_listener(surface, &m_surface);
    }
    ~ContentType()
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

void getContentType(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface)
{
    if (wl_resource_get_destroy_listener(surface, ContentType::surfaceGone)) {
        wl_resource_post_error(manager, WP_CONTENT_TYPE_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED, "the surface has a content type object");
        return;
    }
    static const struct wp_content_type_v1_interface calls{letGo, setContentType};
    make<ContentType>(client, wp_content_type_v1_interface, &calls, wl_resource_get_version(manager), id, surface);
}
}

void announceContentType(wl_display *display)
{
    static const struct wp_content_type_manager_v1_interface calls{letGo, getContentType};
    wl_global_create(display, &wp_content_type_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, wp_content_type_manager_v1_interface, &calls, static_cast<int>(version), id);
    });
}
}
