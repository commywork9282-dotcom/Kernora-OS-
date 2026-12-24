// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
struct PanelMode {
    int32_t width = 0;
    int32_t height = 0;
    int32_t refresh = 0;
    bool preferred = false;
};

struct PanelState {
    bool enabled = false;
    uint32_t mode = 0;
    int32_t x = 0;
    int32_t y = 0;
    double scale = 1;
    uint32_t priority = 0;
    double brightness = 1;
    bool soft = true;
    uint32_t turn = 0;
    bool operator==(const PanelState &) const = default;
};

struct Panel {
    uint32_t name = 0;
    std::string connector;
    std::string maker;
    std::string model;
    std::vector<uint8_t> edid;
    int32_t millimetresWide = 0;
    int32_t millimetresHigh = 0;
    bool internal = false;
    std::vector<PanelMode> modes;
    PanelState state;
    double dimming = 1;
    bool backlight = false;
};

class OutputDevice
{
public:
    OutputDevice(wl_display *display, Panel panel);
    ~OutputDevice();
    OutputDevice(const OutputDevice &) = delete;
    OutputDevice &operator=(const OutputDevice &) = delete;

    static OutputDevice *of(wl_resource *resource);
    std::optional<uint32_t> modeOf(wl_resource *mode) const;
    const Panel &panel() const;
    void set(const PanelState &state, double dimming, bool backlight);
    wl_global *retire();

private:
    struct Seen;
    static void bind(wl_client *client, void *data, uint32_t version, uint32_t id);
    void introduce(Seen &seen) const;
    void sendGeometry(wl_resource *resource) const;
    void sendCurrentMode(const Seen &seen) const;
    uint32_t capabilities() const;
    void forgetAll();

    Panel m_panel;
    std::string m_serial;
    std::string m_vendor;
    std::string m_code;
    std::string m_edid;
    wl_global *m_global;
    std::vector<Seen *> m_seen;
};

std::string base64(const std::vector<uint8_t> &bytes);
std::optional<std::vector<uint8_t>> fromBase64(std::string_view text, size_t most);
}
