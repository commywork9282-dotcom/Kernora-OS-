// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "inhibit.h"

#include "keyboard-shortcuts-inhibit-unstable-v1-server.h"
#include "seat.h"
#include "surface.h"

namespace bridge
{
namespace
{
class Inhibitor
{
public:
    Inhibitor(wl_resource *resource, Surface &surface)
        : m_surface(surface.link())
    {
        surface.shortcutInhibitor = resource;
        set(true);
        if (surface.client().seat().focused(surface)) {
            shortcutInhibitActive(resource);
        }
    }

    ~Inhibitor()
    {
        if (m_surface) {
            m_surface->shortcutInhibitor = nullptr;
            set(false);
        }
    }

private:
    void set(bool on)
    {
        auto &client = m_surface->client();
        kdp::seat::set_shortcuts_inhibited(client.channel(), client.seat().id(), m_surface->node(), on);
        client.flush();
    }

    Link<Surface> m_surface;
};
}

void shortcutInhibitActive(wl_resource *resource)
{
    zwp_keyboard_shortcuts_inhibitor_v1_send_active(resource);
}

void announceShortcutInhibit(wl_display *display)
{
    static const struct zwp_keyboard_shortcuts_inhibitor_v1_interface inhibitorCalls{letGo};
    static const struct zwp_keyboard_shortcuts_inhibit_manager_v1_interface managerCalls{
        .destroy = letGo,
        .inhibit_shortcuts = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface, wl_resource *) {
            auto &target = *from<Surface>(surface);
            if (target.shortcutInhibitor) {
                wl_resource_post_error(manager, ZWP_KEYBOARD_SHORTCUTS_INHIBIT_MANAGER_V1_ERROR_ALREADY_INHIBITED,
                                       "the surface already inhibits shortcuts");
                return;
            }
            make<Inhibitor>(client, zwp_keyboard_shortcuts_inhibitor_v1_interface, &inhibitorCalls, 1, id, target);
        },
    };
    wl_global_create(display, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1, nullptr,
                     [](wl_client *client, void *, uint32_t, uint32_t id) {
                         makePlain(client, zwp_keyboard_shortcuts_inhibit_manager_v1_interface, &managerCalls, 1, id);
                     });
}
}
