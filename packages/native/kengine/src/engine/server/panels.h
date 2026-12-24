// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "displays.h"
#include "lights.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace kengine
{
class PanelPower
{
public:
    virtual ~PanelPower() = default;
    virtual bool supportsPower() const = 0;
    virtual bool setPower(bool on) = 0;
};

struct PanelState {
    bool enabled = false;
    uint32_t mode = 0;
    int32_t x = 0;
    int32_t y = 0;
    float scale = 1;
    uint32_t priority = 0;
    float brightness = 1;

    bool operator==(const PanelState &) const = default;
};

struct Panel {
    uint32_t name = 0;
    Monitor monitor;
    std::vector<Mode> modes;
    PanelState state;
    Turn turn = Turn::None;
    bool soft = true;
    bool powerSupported = false;
    uint32_t power = 0;

    bool operator==(const Panel &) const = default;
};

struct PanelWish {
    uint32_t name = 0;
    PanelState state;
    std::optional<bool> soft{};
    std::optional<Turn> turn{};
};

class PanelKeeper
{
public:
    virtual ~PanelKeeper() = default;
    virtual void applyPanels(std::vector<PanelWish> wishes, std::function<void(bool)> done) = 0;
    virtual void powerPanel(uint32_t name, uint32_t mode) = 0;
    virtual void dimPanel(uint32_t name, float factor) = 0;
    virtual void setBacklight(uint32_t name, Backlight backlight, std::optional<float> level) = 0;
    virtual void setWarmth(int kelvin, Nanoseconds duration) = 0;
};

class PanelWatcher
{
public:
    virtual ~PanelWatcher() = default;
    virtual void panelsChanged(const std::vector<Panel> &panels) = 0;
    virtual void panelLit(uint32_t name, float level) = 0;
};

class Panels
{
public:
    void keep(PanelKeeper *keeper);
    PanelKeeper *keeper() const;
    const std::vector<Panel> &all() const;
    const Panel *find(uint32_t name) const;
    void show(std::vector<Panel> panels);
    void light(uint32_t name, float level);
    void watch(PanelWatcher &watcher);
    void unwatch(PanelWatcher &watcher);

private:
    PanelKeeper *m_keeper = nullptr;
    std::vector<Panel> m_panels;
    std::vector<PanelWatcher *> m_watchers;
};
}
