// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "settings.h"

#include <cstdint>
#include <optional>
#include <string>

namespace kdengine
{
struct KeyboardHabits {
    std::string model;
    std::string layouts;
    std::string variants;
    std::optional<std::string> options;
    int delay = 600;
    int rate = 25;
    std::optional<bool> numLock;

    static KeyboardHabits read(const Settings &layout, const Settings &input);
};

enum class DeviceKind {
    Keyboard,
    Touchpad,
    Pointer,
    Other,
};

struct DeviceHabits {
    std::optional<bool> enabled;
    std::optional<bool> leftHanded;
    std::optional<bool> naturalScroll;
    std::optional<bool> tapToClick;
    std::optional<bool> tapAndDrag;
    std::optional<bool> tapDragLock;
    std::optional<bool> middleEmulation;
    std::optional<bool> threeFingerTapIsMiddle;
    std::optional<bool> disableWhileTyping;
    std::optional<bool> disableWithMouse;
    std::optional<double> acceleration;
    std::optional<uint32_t> accelerationProfile;
    std::optional<uint32_t> scrollMethod;
    std::optional<uint32_t> scrollButton;
    std::optional<uint32_t> clickMethod;
    double scrollFactor = 1;

    static DeviceHabits read(const Settings &input, DeviceKind kind, uint32_t vendor, uint32_t product, const std::string &name);
};
}
