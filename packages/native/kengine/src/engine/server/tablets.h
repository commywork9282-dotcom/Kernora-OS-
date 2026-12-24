// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"
#include "../habits.h"
#include "../motion.h"

#include <cstdint>
#include <string>
#include <vector>

namespace kengine
{
enum TabletCapability : uint32_t {
    TabletPressure = 1,
    TabletTilt = 2,
};

enum TabletDeviceKind : uint32_t {
    TabletPenDevice = 1,
    TabletPadDevice = 2,
};

enum class TabletPhase : uint32_t {
    ProximityIn = 1,
    ProximityOut,
    Motion,
    Down,
    Up,
    Button,
    PadEnter,
    PadLeave,
    PadButton,
    PadRing,
    PadStrip,
};

struct TabletDevice {
    uint32_t id = 0;
    uint32_t group = 0;
    uint32_t kind = 0;
    uint32_t vendor = 0;
    uint32_t product = 0;
    uint32_t buttons = 0;
    std::string name;
    std::string path;
    std::vector<uint32_t> padGroups;
    DeviceMapping mapping{};
};

struct TabletTool {
    uint32_t id = 0;
    uint32_t device = 0;
    uint32_t type = 0;
    uint64_t serial = 0;
    uint64_t hardware = 0;
    uint32_t capabilities = 0;
};

struct TabletEvent {
    Nanoseconds time = 0;
    uint32_t device = 0;
    uint32_t tool = 0;
    TabletPhase phase = TabletPhase::Motion;
    Point point{};
    float pressure = 0;
    float tiltX = 0;
    float tiltY = 0;
    uint32_t code = 0;
    bool pressed = false;
    uint32_t group = 0;
    uint32_t mode = 0;
    float value = 0;
};
}
