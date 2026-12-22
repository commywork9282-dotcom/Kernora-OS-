// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "session_lock.h"

#include "kde-lockscreen-overlay-v1-server.h"
#include "programs.h"
#include "surface.h"

namespace bridge
{
bool mayUseLockOverlay(const std::filesystem::path &program)
{
    static Programs programs({"/usr/share/applications"});
    return programs.mayUse(program, lockOverlayName);
}

void announceLockOverlay(wl_display *display)
{
    static const struct kde_lockscreen_overlay_v1_interface calls{
        .allow = [](wl_client *, wl_resource *overlay, wl_resource *resource) {
            Surface &surface = *from<Surface>(resource);
            if (surface.content()) {
                wl_resource_post_error(overlay, KDE_LOCKSCREEN_OVERLAY_V1_ERROR_INVALID_SURFACE_STATE, "the surface is mapped");
                return;
            }
            Client &client = surface.client();
            kdp::connection::allow_lock_overlay(client.channel(), Client::home, surface.node());
            client.flush();
        },
        .destroy = letGo,
    };
    wl_global_create(display, &kde_lockscreen_overlay_v1_interface, 1, nullptr,
                     [](wl_client *client, void *, uint32_t, uint32_t id) {
                         const auto &program = Client::of(client).program();
                         if (program && mayUseLockOverlay(*program)) {
                             makePlain(client, kde_lockscreen_overlay_v1_interface, &calls, 1, id);
                         }
                     });
}
}
