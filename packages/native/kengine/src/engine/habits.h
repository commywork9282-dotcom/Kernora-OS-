// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "settings.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace kengine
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
    std::optional<bool> leftMiddleRightTap;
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

enum class DeviceSetting : uint32_t {
    Enabled, LeftHanded, NaturalScroll, TapToClick, TapAndDrag, TapDragLock, MiddleEmulation,
    LmrTapButtonMap, DisableWhileTyping, DisableWithMouse, Acceleration, AccelerationProfile,
    ScrollMethod, ScrollButton, ClickMethod, ScrollFactor, Count,
};

inline constexpr std::array deviceSettingKeys{
    "Enabled", "LeftHanded", "NaturalScroll", "TapToClick", "TapAndDrag", "TapDragLock",
    "MiddleButtonEmulation", "LmrTapButtonMap", "DisableWhileTyping", "DisableEventsOnExternalMouse",
    "PointerAcceleration", "PointerAccelerationProfile", "ScrollMethod", "ScrollButton", "ClickMethod", "ScrollFactor",
};

enum DeviceCapability : uint32_t {
    DeviceKeyboard = 1, DeviceAlphaKeyboard = 2, DevicePointer = 4, DeviceTouchpad = 8,
    DeviceTouch = 16, DeviceTabletTool = 32, DeviceTabletPad = 64, DeviceGesture = 128, DeviceSwitch = 256,
    DeviceLid = 512, DeviceFold = 1024, DeviceBystander = 2048,
};

struct DeviceProperty {
    float value = 0;
    float fallback = 0;
    uint32_t supported = 0;
    bool accepts(DeviceSetting setting, float candidate) const;
};

struct InputDevice {
    std::string sysname;
    std::string name;
    uint32_t vendor = 0;
    uint32_t product = 0;
    uint32_t capabilities = 0;
    uint32_t buttons = 0;
    uint32_t taps = 0;
    std::array<DeviceProperty, static_cast<size_t>(DeviceSetting::Count)> properties{};
    std::function<bool(DeviceSetting, float)> apply;
};

class InputDeviceObserver
{
public:
    virtual ~InputDeviceObserver() = default;
    virtual void deviceAdded(InputDevice device) = 0;
    virtual void deviceRemoved(std::string_view sysname) = 0;
};

bool validDeviceSysname(std::string_view sysname);
}
