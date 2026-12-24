// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "resource.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace bridge
{
class OutputDevice;
class Panels;

struct PanelChange {
    std::optional<bool> enabled;
    std::optional<uint32_t> mode;
    std::optional<std::pair<int32_t, int32_t>> place;
    std::optional<double> scale;
    std::optional<uint32_t> turn;
    std::optional<double> brightness;
    std::optional<double> dimming;
};

class OutputConfiguration : public Linked<OutputConfiguration>
{
public:
    OutputConfiguration(wl_resource *resource, Panels &panels);
    static void announce(wl_display *display, Panels &panels);

    void enable(wl_resource *device, int32_t on);
    void mode(wl_resource *device, wl_resource *mode);
    void transform(wl_resource *device, int32_t transform);
    void position(wl_resource *device, int32_t x, int32_t y);
    void scale(wl_resource *device, wl_fixed_t scale);
    void apply();
    void set_priority(wl_resource *device, uint32_t priority);
    void set_brightness(wl_resource *device, uint32_t brightness);
    void set_dimming(wl_resource *device, uint32_t multiplier);

    void answer(bool good);
    void devicesChanged();

private:
    PanelChange *changeOf(wl_resource *device);
    void refuse(const char *reason);

    wl_resource *m_resource;
    Panels &m_panels;
    std::map<uint32_t, PanelChange> m_changes;
    std::vector<std::pair<uint32_t, uint32_t>> m_order;
    bool m_applied = false;
    bool m_lost = false;
};
}
