// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

struct wl_display;
struct wl_resource;

namespace bridge
{
class KeyStates
{
public:
    static constexpr std::string_view name = "org_kde_kwin_keystate";

    void announce(wl_display *display);
    void modifiers(uint32_t depressed, uint32_t latched, uint32_t locked);
    void tell(wl_resource *watcher) const;

private:
    uint32_t m_depressed = 0;
    uint32_t m_latched = 0;
    uint32_t m_locked = 0;
    std::vector<wl_resource *> m_watchers;
};
}
