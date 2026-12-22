// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cursor_shape.h"

#include "seat.h"

#include <cursor-shape-v1-server.h>

namespace bridge
{
namespace
{
struct Device {
    Device(wl_resource *object, wl_resource *pointer)
        : resource(object)
        , seat(from<Seat>(pointer))
    {
        pointerGone.notify = [](wl_listener *listener, void *) {
            Device *self = wl_container_of(listener, self, pointerGone);
            self->seat = nullptr;
            wl_list_remove(&listener->link);
            wl_list_init(&listener->link);
        };
        if (pointer) {
            wl_resource_add_destroy_listener(pointer, &pointerGone);
        } else {
            wl_list_init(&pointerGone.link);
        }
    }

    ~Device()
    {
        wl_list_remove(&pointerGone.link);
    }

    void set(uint32_t serial, uint32_t shape)
    {
        if (shape < WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT || shape > WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_OUT) {
            wl_resource_post_error(resource, WP_CURSOR_SHAPE_DEVICE_V1_ERROR_INVALID_SHAPE, "invalid pointer shape");
        } else if (seat) {
            seat->setCursorShape(serial, shape);
        }
    }

    wl_resource *resource;
    Seat *seat;
    wl_listener pointerGone{};
};

void getPointer(wl_client *client, wl_resource *, uint32_t id, wl_resource *pointer)
{
    static const struct wp_cursor_shape_device_v1_interface calls{letGo, on<&Device::set>};
    make<Device>(client, wp_cursor_shape_device_v1_interface, &calls, 1, id, pointer);
}

const struct wp_cursor_shape_manager_v1_interface calls{
    .destroy = letGo,
    .get_pointer = getPointer,
    .get_tablet_tool_v2 = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *) {
        getPointer(client, manager, id, nullptr);
    },
};
}

void announceCursorShape(wl_display *display)
{
    wl_global_create(display, &wp_cursor_shape_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, wp_cursor_shape_manager_v1_interface, &calls, static_cast<int>(version), id);
    });
}
}
