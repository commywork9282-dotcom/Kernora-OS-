// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "output_device.h"

#include "resource.h"

#include <algorithm>
#include <cmath>
#include <edid.h>
#include <kde-output-device-v2-server.h>
#include <span>

namespace bridge
{
namespace
{
constexpr int deviceVersion = 11;
constexpr double tenThousand = 10000;
constexpr uint32_t paperNits = 200;
constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

uint32_t parts(double value)
{
    return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0, 1.0) * tenThousand));
}

std::string codeOf(const std::string &text)
{
    const std::string hash = kengine::md5(std::span(reinterpret_cast<const uint8_t *>(text.data()), text.size()));
    return hash.substr(0, 8) + '-' + hash.substr(8, 4) + "-3" + hash.substr(13, 3) + "-8" + hash.substr(17, 3) + '-' + hash.substr(20, 12);
}
}

std::string base64(const std::vector<uint8_t> &bytes)
{
    std::string text;
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const size_t left = bytes.size() - i;
        const uint32_t group = uint32_t{bytes[i]} << 16 | (left > 1 ? uint32_t{bytes[i + 1]} << 8 : 0) | (left > 2 ? bytes[i + 2] : 0u);
        text += digits[group >> 18];
        text += digits[group >> 12 & 63];
        text += left > 1 ? digits[group >> 6 & 63] : '=';
        text += left > 2 ? digits[group & 63] : '=';
    }
    return text;
}

std::optional<std::vector<uint8_t>> fromBase64(std::string_view text, size_t most)
{
    while (!text.empty() && text.back() == '=') {
        text.remove_suffix(1);
    }
    if (text.size() / 4 * 3 > most) {
        return {};
    }
    std::vector<uint8_t> bytes;
    uint32_t group = 0;
    int bits = 0;
    for (const char letter : text) {
        const size_t digit = digits.find(letter);
        if (digit == std::string_view::npos) {
            return {};
        }
        group = group << 6 | static_cast<uint32_t>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<uint8_t>(group >> bits));
        }
    }
    return bytes;
}

struct OutputDevice::Seen {
    OutputDevice *device;
    wl_resource *resource;
    std::vector<wl_resource *> modes;

    ~Seen()
    {
        for (wl_resource *mode : modes) {
            if (mode) {
                wl_resource_set_user_data(mode, nullptr);
            }
        }
        if (device) {
            std::erase(device->m_seen, this);
        }
    }
};

OutputDevice::OutputDevice(wl_display *display, Panel panel)
    : m_panel(std::move(panel))
    , m_edid(base64(m_panel.edid))
    , m_global(wl_global_create(display, &kde_output_device_v2_interface, deviceVersion, this, bind))
{
    if (const auto edid = kengine::Edid::read(m_panel.edid)) {
        m_serial = edid->serial;
        m_vendor = edid->maker;
    }
    m_code = codeOf(m_panel.connector + ':' + m_vendor + ':' + m_panel.model + ':' + m_serial);
}

OutputDevice::~OutputDevice()
{
    forgetAll();
    if (m_global) {
        wl_global_destroy(m_global);
    }
}

void OutputDevice::forgetAll()
{
    for (Seen *seen : m_seen) {
        seen->device = nullptr;
    }
    m_seen.clear();
}

wl_global *OutputDevice::retire()
{
    forgetAll();
    return std::exchange(m_global, nullptr);
}

OutputDevice *OutputDevice::of(wl_resource *resource)
{
    const Seen *seen = from<Seen>(resource);
    return seen ? seen->device : nullptr;
}

std::optional<uint32_t> OutputDevice::modeOf(wl_resource *mode) const
{
    const Seen *seen = from<Seen>(mode);
    if (!seen || seen->device != this) {
        return {};
    }
    const auto at = std::ranges::find(seen->modes, mode);
    return at == seen->modes.end() ? std::nullopt : std::optional(static_cast<uint32_t>(at - seen->modes.begin()));
}

const Panel &OutputDevice::panel() const
{
    return m_panel;
}

void OutputDevice::bind(wl_client *client, void *data, uint32_t version, uint32_t id)
{
    auto *device = static_cast<OutputDevice *>(data);
    wl_resource *resource = wl_resource_create(client, &kde_output_device_v2_interface, static_cast<int>(version), id);
    if (!resource) {
        wl_client_post_no_memory(client);
        return;
    }
    auto *seen = new Seen{device, resource, {}};
    wl_resource_set_implementation(resource, nullptr, seen, discard<Seen>);
    if (device) {
        device->m_seen.push_back(seen);
        device->introduce(*seen);
    }
}

void OutputDevice::introduce(Seen &seen) const
{
    wl_resource *resource = seen.resource;
    const int version = wl_resource_get_version(resource);
    const PanelState &state = m_panel.state;
    const auto known = [version](int since) {
        return version >= since;
    };
    sendGeometry(resource);
    kde_output_device_v2_send_scale(resource, wl_fixed_from_double(state.scale));
    kde_output_device_v2_send_eisa_id(resource, m_vendor.c_str());
    if (known(KDE_OUTPUT_DEVICE_V2_NAME_SINCE_VERSION)) {
        kde_output_device_v2_send_name(resource, m_panel.connector.c_str());
    }
    kde_output_device_v2_send_serial_number(resource, m_serial.c_str());
    for (const PanelMode &mode : m_panel.modes) {
        wl_resource *shown = makePlain(wl_resource_get_client(resource), kde_output_device_mode_v2_interface, nullptr, 1, 0, &seen, [](wl_resource *gone) {
            if (Seen *owner = from<Seen>(gone)) {
                std::ranges::replace(owner->modes, gone, static_cast<wl_resource *>(nullptr));
            }
        });
        if (!shown) {
            return;
        }
        seen.modes.push_back(shown);
        kde_output_device_v2_send_mode(resource, shown);
        kde_output_device_mode_v2_send_size(shown, mode.width, mode.height);
        kde_output_device_mode_v2_send_refresh(shown, mode.refresh);
        if (mode.preferred) {
            kde_output_device_mode_v2_send_preferred(shown);
        }
    }
    sendCurrentMode(seen);
    kde_output_device_v2_send_uuid(resource, m_code.c_str());
    kde_output_device_v2_send_edid(resource, m_edid.c_str());
    kde_output_device_v2_send_enabled(resource, state.enabled);
    kde_output_device_v2_send_capabilities(resource, capabilities());
    kde_output_device_v2_send_overscan(resource, 0);
    kde_output_device_v2_send_vrr_policy(resource, KDE_OUTPUT_DEVICE_V2_VRR_POLICY_AUTOMATIC);
    kde_output_device_v2_send_rgb_range(resource, KDE_OUTPUT_DEVICE_V2_RGB_RANGE_AUTOMATIC);
    if (known(KDE_OUTPUT_DEVICE_V2_HIGH_DYNAMIC_RANGE_SINCE_VERSION)) {
        kde_output_device_v2_send_high_dynamic_range(resource, 0);
        kde_output_device_v2_send_sdr_brightness(resource, paperNits);
        kde_output_device_v2_send_wide_color_gamut(resource, 0);
    }
    if (known(KDE_OUTPUT_DEVICE_V2_AUTO_ROTATE_POLICY_SINCE_VERSION)) {
        kde_output_device_v2_send_auto_rotate_policy(resource, KDE_OUTPUT_DEVICE_V2_AUTO_ROTATE_POLICY_IN_TABLET_MODE);
    }
    if (known(KDE_OUTPUT_DEVICE_V2_ICC_PROFILE_PATH_SINCE_VERSION)) {
        kde_output_device_v2_send_icc_profile_path(resource, "");
    }
    if (known(KDE_OUTPUT_DEVICE_V2_BRIGHTNESS_METADATA_SINCE_VERSION)) {
        kde_output_device_v2_send_brightness_metadata(resource, 0, 0, 0);
        kde_output_device_v2_send_brightness_overrides(resource, -1, -1, -1);
        kde_output_device_v2_send_sdr_gamut_wideness(resource, 0);
    }
    if (known(KDE_OUTPUT_DEVICE_V2_COLOR_PROFILE_SOURCE_SINCE_VERSION)) {
        kde_output_device_v2_send_color_profile_source(resource, KDE_OUTPUT_DEVICE_V2_COLOR_PROFILE_SOURCE_SRGB);
    }
    if (known(KDE_OUTPUT_DEVICE_V2_BRIGHTNESS_SINCE_VERSION)) {
        kde_output_device_v2_send_brightness(resource, parts(state.brightness));
    }
    if (known(KDE_OUTPUT_DEVICE_V2_COLOR_POWER_TRADEOFF_SINCE_VERSION)) {
        kde_output_device_v2_send_color_power_tradeoff(resource, KDE_OUTPUT_DEVICE_V2_COLOR_POWER_TRADEOFF_EFFICIENCY);
    }
    if (known(KDE_OUTPUT_DEVICE_V2_DIMMING_SINCE_VERSION)) {
        kde_output_device_v2_send_dimming(resource, parts(m_panel.dimming));
    }
    kde_output_device_v2_send_done(resource);
}

void OutputDevice::sendGeometry(wl_resource *resource) const
{
    kde_output_device_v2_send_geometry(resource, m_panel.state.x, m_panel.state.y, m_panel.millimetresWide, m_panel.millimetresHigh, KDE_OUTPUT_DEVICE_V2_SUBPIXEL_UNKNOWN,
                                       m_panel.maker.c_str(), m_panel.model.c_str(), KDE_OUTPUT_DEVICE_V2_TRANSFORM_NORMAL);
}

void OutputDevice::sendCurrentMode(const Seen &seen) const
{
    if (m_panel.state.mode < seen.modes.size() && seen.modes[m_panel.state.mode]) {
        kde_output_device_v2_send_current_mode(seen.resource, seen.modes[m_panel.state.mode]);
    }
}

uint32_t OutputDevice::capabilities() const
{
    return m_panel.backlight || m_panel.state.soft ? KDE_OUTPUT_DEVICE_V2_CAPABILITY_BRIGHTNESS : 0;
}

void OutputDevice::set(const PanelState &state, double dimming, bool backlight)
{
    const PanelState old = std::exchange(m_panel.state, state);
    const double oldDimming = m_panel.dimming;
    const uint32_t oldCapabilities = old.soft || m_panel.backlight ? KDE_OUTPUT_DEVICE_V2_CAPABILITY_BRIGHTNESS : 0;
    m_panel.dimming = dimming;
    m_panel.backlight = backlight;
    if (old == state && oldDimming == dimming && oldCapabilities == capabilities()) {
        return;
    }
    for (const Seen *seen : m_seen) {
        wl_resource *resource = seen->resource;
        const int version = wl_resource_get_version(resource);
        if (old.x != state.x || old.y != state.y) {
            sendGeometry(resource);
        }
        if (old.scale != state.scale) {
            kde_output_device_v2_send_scale(resource, wl_fixed_from_double(state.scale));
        }
        if (old.mode != state.mode) {
            sendCurrentMode(*seen);
        }
        if (old.enabled != state.enabled) {
            kde_output_device_v2_send_enabled(resource, state.enabled);
        }
        if (oldCapabilities != capabilities()) {
            kde_output_device_v2_send_capabilities(resource, capabilities());
        }
        if (old.brightness != state.brightness && version >= KDE_OUTPUT_DEVICE_V2_BRIGHTNESS_SINCE_VERSION) {
            kde_output_device_v2_send_brightness(resource, parts(state.brightness));
        }
        if (oldDimming != dimming && version >= KDE_OUTPUT_DEVICE_V2_DIMMING_SINCE_VERSION) {
            kde_output_device_v2_send_dimming(resource, parts(dimming));
        }
        kde_output_device_v2_send_done(resource);
    }
}
}
