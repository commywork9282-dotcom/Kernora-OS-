// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "geometry.h"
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

enum class DeviceText : uint32_t {
    OutputName, OutputArea, InputArea, Calibration, PressureCurve, Count,
};

inline constexpr std::array deviceTextKeys{
    "OutputName", "OutputArea", "InputArea", "CalibrationMatrix", "TabletToolPressureCurve",
};

using DeviceTexts = std::array<std::string, deviceTextKeys.size()>;

struct Calibration {
    std::array<float, 6> cells{1, 0, 0, 0, 1, 0};

    static std::optional<Calibration> from(std::string_view text);
    std::string text() const;
    Calibration turned(uint32_t orientation) const;
    bool operator==(const Calibration &) const = default;
};

struct PressureCurve {
    double x1 = 0;
    double y1 = 0;
    double x2 = 1;
    double y2 = 1;

    static std::optional<PressureCurve> from(std::string_view text);
    double at(double pressure) const;
    bool operator==(const PressureCurve &) const = default;
};

struct DeviceMapping {
    std::string output;
    bool wholeDesktop = false;
    Rect area{0, 0, 1, 1};
};

double decimal(float value);
std::optional<Rect> deviceArea(std::string_view text);
bool validDeviceText(DeviceText which, std::string_view text);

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
    std::optional<bool> mapToWorkspace;
    std::optional<uint32_t> orientation;
    std::optional<double> pressureMin;
    std::optional<double> pressureMax;
    std::array<std::optional<std::string>, deviceTextKeys.size()> texts;

    static DeviceHabits read(const Settings &input, uint32_t capabilities, uint32_t vendor, uint32_t product, const std::string &name);
    static DeviceHabits usual(const Settings &input, uint32_t capabilities);
};

enum class DeviceSetting : uint32_t {
    Enabled, LeftHanded, NaturalScroll, TapToClick, TapAndDrag, TapDragLock, MiddleEmulation,
    LmrTapButtonMap, DisableWhileTyping, DisableWithMouse, Acceleration, AccelerationProfile,
    ScrollMethod, ScrollButton, ClickMethod, ScrollFactor, MapToWorkspace, Orientation, PressureMin, PressureMax, Count,
};

inline constexpr std::array deviceSettingKeys{
    "Enabled", "LeftHanded", "NaturalScroll", "TapToClick", "TapAndDrag", "TapDragLock",
    "MiddleButtonEmulation", "LmrTapButtonMap", "DisableWhileTyping", "DisableEventsOnExternalMouse",
    "PointerAcceleration", "PointerAccelerationProfile", "ScrollMethod", "ScrollButton", "ClickMethod", "ScrollFactor",
    "MapToWorkspace", "Orientation", "TabletToolPressureRangeMin", "TabletToolPressureRangeMax",
};
static_assert(deviceSettingKeys.size() == static_cast<size_t>(DeviceSetting::Count));
static_assert(deviceTextKeys.size() == static_cast<size_t>(DeviceText::Count));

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

struct DeviceTextProperty {
    std::string value;
    std::string fallback;
    bool supported = false;
};

struct InputDevice {
    std::string sysname;
    std::string name;
    uint32_t vendor = 0;
    uint32_t product = 0;
    uint32_t capabilities = 0;
    uint32_t buttons = 0;
    uint32_t taps = 0;
    uint32_t group = 0;
    int32_t padButtons = -1;
    Size millimetres{-1, -1};
    std::array<DeviceProperty, static_cast<size_t>(DeviceSetting::Count)> properties{};
    std::array<DeviceTextProperty, deviceTextKeys.size()> texts{};
    std::function<bool(DeviceSetting, float)> apply;
    std::function<bool(DeviceText, std::string_view)> applyText;
};

class InputDeviceObserver
{
public:
    virtual ~InputDeviceObserver() = default;
    virtual void deviceAdded(InputDevice device) = 0;
    virtual void deviceRemoved(std::string_view sysname) = 0;
    virtual void deviceSupports(std::string_view sysname, DeviceSetting setting, uint32_t supported) = 0;
};

bool validDeviceSysname(std::string_view sysname);
}
