// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

struct wl_display;
struct wl_resource;

namespace bridge
{
class Screens;

class OutputOrder
{
public:
    explicit OutputOrder(const Screens &screens);
    void announce(wl_display *display);
    void changed() const;

private:
    void send(wl_resource *resource) const;

    const Screens &m_screens;
    std::vector<wl_resource *> m_resources;
};
}
