// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "key_states.h"

#include "resource.h"

#include <algorithm>
#include <keystate-server.h>

namespace bridge
{
namespace
{
struct Known {
    uint32_t key;
    uint32_t modifier;
    int since;
};

constexpr Known known[] = {
    {ORG_KDE_KWIN_KEYSTATE_KEY_ALT, 1 << 3, ORG_KDE_KWIN_KEYSTATE_KEY_ALT_SINCE_VERSION},
    {ORG_KDE_KWIN_KEYSTATE_KEY_SHIFT, 1 << 0, ORG_KDE_KWIN_KEYSTATE_KEY_SHIFT_SINCE_VERSION},
    {ORG_KDE_KWIN_KEYSTATE_KEY_CONTROL, 1 << 2, ORG_KDE_KWIN_KEYSTATE_KEY_CONTROL_SINCE_VERSION},
    {ORG_KDE_KWIN_KEYSTATE_KEY_META, 1 << 6, ORG_KDE_KWIN_KEYSTATE_KEY_META_SINCE_VERSION},
    {ORG_KDE_KWIN_KEYSTATE_KEY_ALTGR, 1 << 7, ORG_KDE_KWIN_KEYSTATE_KEY_ALTGR_SINCE_VERSION},
    {ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, 1 << 1, 1},
    {ORG_KDE_KWIN_KEYSTATE_KEY_NUMLOCK, 1 << 4, 1},
};
}

void KeyStates::announce(wl_display *display)
{
    wl_global_create(display, &org_kde_kwin_keystate_interface, 5, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        static const struct org_kde_kwin_keystate_interface calls{
            [](wl_client *, wl_resource *watcher) {
                from<KeyStates>(watcher)->tell(watcher);
            },
            letGo,
        };
        auto &states = *static_cast<KeyStates *>(data);
        if (wl_resource *watcher = makePlain(client, org_kde_kwin_keystate_interface, &calls, static_cast<int>(version), id, &states, [](wl_resource *gone) {
                std::erase(from<KeyStates>(gone)->m_watchers, gone);
            })) {
            states.m_watchers.push_back(watcher);
        }
    });
}

void KeyStates::modifiers(uint32_t depressed, uint32_t latched, uint32_t locked)
{
    if (depressed == m_depressed && latched == m_latched && locked == m_locked) {
        return;
    }
    m_depressed = depressed;
    m_latched = latched;
    m_locked = locked;
    for (wl_resource *watcher : m_watchers) {
        tell(watcher);
    }
}

void KeyStates::tell(wl_resource *watcher) const
{
    const int version = wl_resource_get_version(watcher);
    org_kde_kwin_keystate_send_stateChanged(watcher, ORG_KDE_KWIN_KEYSTATE_KEY_SCROLLLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED);
    for (const Known &one : known) {
        if (version < one.since) {
            continue;
        }
        uint32_t state = ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED;
        if (m_locked & one.modifier) {
            state = ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED;
        } else if (m_latched & one.modifier) {
            state = ORG_KDE_KWIN_KEYSTATE_STATE_LATCHED;
        } else if (m_depressed & one.modifier && version >= ORG_KDE_KWIN_KEYSTATE_STATE_PRESSED_SINCE_VERSION) {
            state = ORG_KDE_KWIN_KEYSTATE_STATE_PRESSED;
        }
        org_kde_kwin_keystate_send_stateChanged(watcher, one.key, state);
    }
}
}
