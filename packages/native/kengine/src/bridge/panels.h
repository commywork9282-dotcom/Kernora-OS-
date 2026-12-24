// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "output_brightness.h"
#include "output_device.h"
#include "output_management.h"
#include "retired.h"

#include <client.h>
#include <map>
#include <memory>
#include <vector>

namespace bridge
{
class Panels final : private kdp::ScreensEvents
{
public:
    Panels(wl_display *display, kdp::Display &engine);
    ~Panels() override;
    Panels(const Panels &) = delete;
    Panels &operator=(const Panels &) = delete;

    const std::map<uint32_t, std::unique_ptr<OutputDevice>> &devices() const;
    void apply(const std::map<uint32_t, PanelChange> &changes, const std::vector<uint32_t> &order, Link<OutputConfiguration> answer);
    void watch(Link<OutputConfiguration> configuration);
    void add(Dimmer &dimmer);
    void forget(Dimmer &dimmer);

private:
    void assign();
    double dimmingOf(uint32_t name) const;

    void screen(uint32_t screen, std::string_view connector, std::string_view maker, std::string_view model, std::span<const std::byte> edid, uint32_t wide, uint32_t high,
                uint32_t internal) override;
    void mode(uint32_t screen, uint32_t mode, uint32_t width, uint32_t height, uint32_t refresh, uint32_t preferred) override;
    void state(uint32_t screen, uint32_t enabled, uint32_t mode, int32_t x, int32_t y, float scale, uint32_t priority, float brightness, uint32_t soft) override;
    void gone(uint32_t screen) override;
    void done() override;
    void light(uint32_t screen, float level) override;
    void applied(uint32_t serial, uint32_t good) override;
    void power(uint32_t, uint32_t, uint32_t) override {}
    void turned(uint32_t screen, uint32_t turn) override;

    wl_display *m_display;
    kdp::Display &m_engine;
    uint32_t m_screens;
    uint32_t m_serial = 0;
    std::map<uint32_t, std::unique_ptr<OutputDevice>> m_devices;
    std::map<uint32_t, Panel> m_fresh;
    std::map<uint32_t, PanelState> m_states;
    std::map<uint32_t, double> m_dimming;
    std::map<uint32_t, Dimmer *> m_assigned;
    std::vector<Dimmer *> m_dimmers;
    std::map<uint32_t, Link<OutputConfiguration>> m_waiting;
    std::vector<Link<OutputConfiguration>> m_open;
    Retired m_retired;
};
}
