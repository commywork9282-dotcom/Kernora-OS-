// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
struct Panel;
class Panels;

class Dimmer
{
public:
    Dimmer(wl_resource *resource, Panels &panels);
    ~Dimmer();
    Dimmer(const Dimmer &) = delete;
    Dimmer &operator=(const Dimmer &) = delete;
    static void announce(wl_display *display, Panels &panels);

    void set_internal(uint32_t internal);
    void set_edid(const char *text);
    void set_max_brightness(uint32_t value);
    void set_observed_brightness(uint32_t value);
    void commit();

    bool fits(const Panel &panel) const;
    bool glides() const;
    std::optional<float> observed() const;
    void ask(float level);
    void panelsGone();

private:
    uint32_t least() const;

    wl_resource *m_resource;
    Panels *m_panels;
    std::vector<uint8_t> m_edid;
    std::optional<uint32_t> m_observed;
    uint32_t m_most = 0;
    bool m_internal = false;
    bool m_ready = false;
};
}
