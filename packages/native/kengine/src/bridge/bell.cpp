// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "bell.h"

#include "connection.h"
#include "surface.h"
#include "xdg-system-bell-v1-server.h"

namespace bridge
{
namespace
{
const struct xdg_system_bell_v1_interface calls{
    .destroy = letGo,
    .ring = [](wl_client *client, wl_resource *, wl_resource *surface) {
        kdp::connection::ring(Client::of(client).channel(), Client::home, surface ? from<Surface>(surface)->node() : 0);
    },
};
}

void announceBell(wl_display *display)
{
    wl_global_create(display, &xdg_system_bell_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t, uint32_t id) {
        makePlain(client, xdg_system_bell_v1_interface, &calls, 1, id);
    });
}
}
