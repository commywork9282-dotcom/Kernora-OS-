// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

struct wl_display;
struct wl_resource;

namespace bridge
{
class Launches
{
public:
    static constexpr std::string_view name = "org_kde_plasma_activation_feedback";

    void announce(wl_display *display);
    void show(const std::string &app);
    void finish();

private:
    std::vector<wl_resource *> m_watchers;
    std::vector<wl_resource *> m_current;
};
}
