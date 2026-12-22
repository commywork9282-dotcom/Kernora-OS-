// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "surface.h"

#include <optional>
#include <utility>

namespace bridge
{
class Manner final : public Linked<Manner>
{
public:
    static void announce(wl_display *display);

    Manner(wl_resource *resource, Surface &surface);

    void set_output(wl_resource *output);
    void set_position(int32_t x, int32_t y);
    void set_role(uint32_t role);
    void set_panel_behavior(uint32_t behavior);
    void set_skip_taskbar(uint32_t skip);
    void set_panel_takes_focus(uint32_t takes);
    void set_skip_switcher(uint32_t skip);
    void open_under_cursor();
    void refuse();

    void tell(uint32_t window) const;
    uint32_t windowKind() const;

private:
    void changed() const;
    uint32_t keys() const;
    uint32_t hints() const;

    wl_resource *m_resource;
    Client &m_client;
    Link<Surface> m_surface;
    uint32_t m_role = 0;
    std::optional<std::pair<int32_t, int32_t>> m_at;
    bool m_takesKeys = false;
    bool m_noTask = false;
    bool m_noSwitch = false;
    bool m_underPointer = false;
};
}
