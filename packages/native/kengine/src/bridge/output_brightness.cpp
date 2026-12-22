// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "output_brightness.h"

#include "output_device.h"
#include "panels.h"
#include "resource.h"

#include <algorithm>
#include <cmath>
#include <kde-external-brightness-v1-server.h>

namespace bridge
{
namespace
{
constexpr int brightnessVersion = 2;
constexpr uint32_t fewSteps = 5;
constexpr size_t longestEdid = 32768;

const struct kde_external_brightness_device_v1_interface dimmerCalls = {
    .destroy = letGo,
    .set_internal = on<&Dimmer::set_internal>,
    .set_edid = on<&Dimmer::set_edid>,
    .set_max_brightness = on<&Dimmer::set_max_brightness>,
    .commit = on<&Dimmer::commit>,
    .set_observed_brightness = on<&Dimmer::set_observed_brightness>,
};

const struct kde_external_brightness_v1_interface brightnessCalls = {
    .destroy = letGo,
    .create_brightness_control = [](wl_client *client, wl_resource *manager, uint32_t id) {
        make<Dimmer>(client, kde_external_brightness_device_v1_interface, &dimmerCalls, wl_resource_get_version(manager), id, *from<Panels>(manager));
    },
};
}

void Dimmer::announce(wl_display *display, Panels &panels)
{
    wl_global_create(display, &kde_external_brightness_v1_interface, brightnessVersion, &panels, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, kde_external_brightness_v1_interface, &brightnessCalls, static_cast<int>(version), id, data);
    });
}

Dimmer::Dimmer(wl_resource *resource, Panels &panels)
    : m_resource(resource)
    , m_panels(&panels)
{
}

Dimmer::~Dimmer()
{
    if (m_panels) {
        m_panels->forget(*this);
    }
}

void Dimmer::panelsGone()
{
    m_panels = nullptr;
}

void Dimmer::set_internal(uint32_t internal)
{
    m_internal = internal == 1;
}

void Dimmer::set_edid(const char *text)
{
    m_edid = fromBase64(text, longestEdid).value_or(std::vector<uint8_t>{});
}

void Dimmer::set_max_brightness(uint32_t value)
{
    m_most = value;
}

void Dimmer::set_observed_brightness(uint32_t value)
{
    m_observed = value;
}

void Dimmer::commit()
{
    if (!m_ready && m_panels) {
        m_ready = true;
        m_panels->add(*this);
    }
}

bool Dimmer::fits(const Panel &panel) const
{
    if (m_internal != panel.internal) {
        return false;
    }
    return m_internal || (!m_edid.empty() && m_edid.size() <= panel.edid.size() && std::ranges::equal(m_edid, std::span(panel.edid).first(m_edid.size())));
}

uint32_t Dimmer::least() const
{
    return m_internal ? 1 : 0;
}

bool Dimmer::glides() const
{
    return m_internal && m_most >= least() + fewSteps;
}

std::optional<float> Dimmer::observed() const
{
    if (!m_observed || m_most <= least()) {
        return {};
    }
    return static_cast<float>(std::clamp((static_cast<double>(*m_observed) - least()) / (static_cast<double>(m_most) - least()), 0.0, 1.0));
}

void Dimmer::ask(float level)
{
    m_observed.reset();
    const double from = least();
    kde_external_brightness_device_v1_send_requested_brightness(m_resource, static_cast<uint32_t>(std::lround(from + (std::max<double>(m_most, from) - from) * level)));
}
}
