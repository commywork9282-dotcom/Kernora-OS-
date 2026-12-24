// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "output_management.h"

#include "output_device.h"
#include "panels.h"

#include <algorithm>
#include <cmath>
#include <kde-output-management-v2-server.h>

namespace bridge
{
namespace
{
constexpr int managementVersion = 12;
constexpr double tenThousand = 10000;
constexpr double scaleSteps = 120;
constexpr double smallestScale = 0.5;
constexpr double largestScale = 5;

const struct kde_output_configuration_v2_interface configurationCalls = {
    .enable = on<&OutputConfiguration::enable>,
    .mode = on<&OutputConfiguration::mode>,
    .transform = on<&OutputConfiguration::transform>,
    .position = on<&OutputConfiguration::position>,
    .scale = on<&OutputConfiguration::scale>,
    .apply = on<&OutputConfiguration::apply>,
    .destroy = letGo,
    .overscan = ignore,
    .set_vrr_policy = ignore,
    .set_rgb_range = ignore,
    .set_primary_output = ignore,
    .set_priority = on<&OutputConfiguration::set_priority>,
    .set_high_dynamic_range = ignore,
    .set_sdr_brightness = ignore,
    .set_wide_color_gamut = ignore,
    .set_auto_rotate_policy = ignore,
    .set_icc_profile_path = ignore,
    .set_brightness_overrides = ignore,
    .set_sdr_gamut_wideness = ignore,
    .set_color_profile_source = ignore,
    .set_brightness = on<&OutputConfiguration::set_brightness>,
    .set_color_power_tradeoff = ignore,
    .set_dimming = on<&OutputConfiguration::set_dimming>,
};

const struct kde_output_management_v2_interface managementCalls = {
    .create_configuration = [](wl_client *client, wl_resource *manager, uint32_t id) {
        make<OutputConfiguration>(client, kde_output_configuration_v2_interface, &configurationCalls, wl_resource_get_version(manager), id, *from<Panels>(manager));
    },
};
}

void OutputConfiguration::announce(wl_display *display, Panels &panels)
{
    wl_global_create(display, &kde_output_management_v2_interface, managementVersion, &panels, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, kde_output_management_v2_interface, &managementCalls, static_cast<int>(version), id, data);
    });
}

OutputConfiguration::OutputConfiguration(wl_resource *resource, Panels &panels)
    : Linked(this)
    , m_resource(resource)
    , m_panels(panels)
{
    m_panels.watch(link());
}

void OutputConfiguration::devicesChanged()
{
    m_lost = true;
}

PanelChange *OutputConfiguration::changeOf(wl_resource *device)
{
    const OutputDevice *output = OutputDevice::of(device);
    return output && !m_lost ? &m_changes[output->panel().name] : nullptr;
}

void OutputConfiguration::enable(wl_resource *device, int32_t on)
{
    if (PanelChange *change = changeOf(device)) {
        change->enabled = on != 0;
    }
}

void OutputConfiguration::mode(wl_resource *device, wl_resource *mode)
{
    const OutputDevice *output = OutputDevice::of(device);
    const auto number = output ? output->modeOf(mode) : std::nullopt;
    if (!number) {
        m_lost = true;
    } else if (PanelChange *change = changeOf(device)) {
        change->mode = *number;
    }
}

void OutputConfiguration::transform(wl_resource *device, int32_t transform)
{
    if (PanelChange *change = changeOf(device)) {
        change->turn = transform >= WL_OUTPUT_TRANSFORM_NORMAL && transform <= WL_OUTPUT_TRANSFORM_FLIPPED_270 ? static_cast<uint32_t>(transform) : 0;
    }
}

void OutputConfiguration::position(wl_resource *device, int32_t x, int32_t y)
{
    if (PanelChange *change = changeOf(device)) {
        change->place = {x, y};
    }
}

void OutputConfiguration::scale(wl_resource *device, wl_fixed_t scale)
{
    const double wanted = std::round(wl_fixed_to_double(scale) * scaleSteps) / scaleSteps;
    if (wanted <= 0) {
        return;
    }
    if (PanelChange *change = changeOf(device)) {
        change->scale = std::clamp(wanted, smallestScale, largestScale);
    }
}

void OutputConfiguration::set_priority(wl_resource *device, uint32_t priority)
{
    if (const OutputDevice *output = OutputDevice::of(device); output && !m_lost && m_order.size() <= m_panels.devices().size()) {
        m_order.emplace_back(priority, output->panel().name);
    }
}

void OutputConfiguration::set_brightness(wl_resource *device, uint32_t brightness)
{
    if (PanelChange *change = changeOf(device)) {
        change->brightness = std::min(brightness / tenThousand, 1.0);
    }
}

void OutputConfiguration::set_dimming(wl_resource *device, uint32_t multiplier)
{
    if (PanelChange *change = changeOf(device)) {
        change->dimming = std::min(multiplier / tenThousand, 1.0);
    }
}

void OutputConfiguration::refuse(const char *reason)
{
    if (wl_resource_get_version(m_resource) >= KDE_OUTPUT_CONFIGURATION_V2_FAILURE_REASON_SINCE_VERSION) {
        kde_output_configuration_v2_send_failure_reason(m_resource, reason);
    }
    kde_output_configuration_v2_send_failed(m_resource);
}

void OutputConfiguration::answer(bool good)
{
    if (good) {
        kde_output_configuration_v2_send_applied(m_resource);
    } else {
        refuse("The driver rejected the output configuration");
    }
}

void OutputConfiguration::apply()
{
    if (m_applied) {
        wl_resource_post_error(m_resource, KDE_OUTPUT_CONFIGURATION_V2_ERROR_ALREADY_APPLIED, "an output configuration can be applied only once");
        return;
    }
    m_applied = true;
    if (m_lost) {
        refuse("One of the relevant outputs is no longer available");
        return;
    }
    const auto lit = [this](const Panel &panel) {
        const auto at = m_changes.find(panel.name);
        return at != m_changes.end() && at->second.enabled ? *at->second.enabled : panel.state.enabled;
    };
    const auto &devices = m_panels.devices();
    if (std::ranges::none_of(devices, [&](const auto &entry) { return lit(entry.second->panel()); })) {
        refuse("Disabling all outputs through configuration changes is not allowed");
        return;
    }
    std::vector<uint32_t> order;
    if (!m_order.empty()) {
        if (m_order.size() != devices.size()) {
            refuse("The provided output order doesn't contain all outputs");
            return;
        }
        std::erase_if(m_order, [&](const auto &entry) {
            const auto at = devices.find(entry.second);
            return at == devices.end() || !lit(at->second->panel());
        });
        std::ranges::stable_sort(m_order, {}, &std::pair<uint32_t, uint32_t>::first);
        for (const auto &[priority, name] : m_order) {
            order.push_back(name);
            if (priority != order.size()) {
                refuse("The provided output order is invalid");
                return;
            }
        }
    }
    m_panels.apply(m_changes, order, link());
}
}
