// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "habits.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <string_view>
#include <utility>

namespace kengine
{
namespace
{
bool equalsFold(std::string_view value, std::string_view word)
{
    if (value.size() != word.size()) {
        return false;
    }
    for (size_t i = 0; i < value.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(value[i])) != word[i]) {
            return false;
        }
    }
    return true;
}

bool isOrientation(uint32_t value)
{
    return value <= 2 || value == 4 || value == 8;
}

std::optional<bool> flag(std::string_view value)
{
    if (equalsFold(value, "true") || value == "1" || equalsFold(value, "yes") || equalsFold(value, "on")) {
        return true;
    }
    if (equalsFold(value, "false") || value == "0" || equalsFold(value, "no") || equalsFold(value, "off")) {
        return false;
    }
    return std::nullopt;
}

template<typename T>
std::optional<T> number(std::string_view value)
{
    if (value.empty()) {
        return std::nullopt;
    }
    T parsed{};
    const char *begin = value.data();
    const char *end = value.data() + value.size();
    const auto outcome = std::from_chars(begin, end, parsed);
    if (outcome.ec != std::errc{} || outcome.ptr != end) {
        return std::nullopt;
    }
    return parsed;
}

std::optional<double> real(std::string_view value)
{
    if (value.empty()) {
        return std::nullopt;
    }
    double parsed = 0;
    const char *begin = value.data();
    const char *end = value.data() + value.size();
    const auto outcome = std::from_chars(begin, end, parsed, std::chars_format::general);
    if (outcome.ec != std::errc{} || outcome.ptr != end || !std::isfinite(parsed)) {
        return std::nullopt;
    }
    return parsed;
}

template<size_t Count>
bool numbers(std::string_view text, std::array<double, Count> &values)
{
    for (size_t index = 0; index < Count; ++index) {
        const size_t comma = text.find(',');
        if ((comma == std::string_view::npos) != (index + 1 == Count)) {
            return false;
        }
        const auto value = real(text.substr(0, comma));
        if (!value || std::abs(*value) > 1000) {
            return false;
        }
        values[index] = *value;
        text.remove_prefix(comma == std::string_view::npos ? text.size() : comma + 1);
    }
    return true;
}

bool hasGroup(const Settings &input, const std::string &group)
{
    return std::ranges::any_of(input.groups(), [&](const std::string &name) {
        return name == group || name.starts_with(group + "][");
    });
}

std::string usualGroup(const Settings &input, uint32_t capabilities)
{
    for (const auto &[capability, name] : {std::pair{DeviceAlphaKeyboard, "Keyboard"}, std::pair{DeviceTouchpad, "Touchpad"}, std::pair{DevicePointer, "Pointer"}}) {
        const std::string group = std::string("Libinput][Defaults][") + name;
        if ((capabilities & capability) && hasGroup(input, group)) {
            return group;
        }
    }
    return "Libinput][Defaults";
}

bool ownOnly(std::string_view key)
{
    return key.starts_with("Output") || key.starts_with("TabletTool") || key == "InputArea";
}

using Lookup = std::function<std::optional<std::string>(const char *)>;

DeviceHabits habitsFrom(const Lookup &get)
{
    DeviceHabits result;
    const auto getFlag = [&](const char *key) -> std::optional<bool> {
        const auto value = get(key);
        return value ? flag(*value) : std::nullopt;
    };
    const auto getReal = [&](const char *key, double low, double high) -> std::optional<double> {
        const auto value = get(key);
        const auto parsed = value ? real(*value) : std::nullopt;
        return parsed && *parsed >= low && *parsed <= high ? parsed : std::nullopt;
    };
    const auto getNumber = [&](const char *key, const auto &fits) -> std::optional<uint32_t> {
        const auto value = get(key);
        const auto parsed = value ? number<uint32_t>(*value) : std::nullopt;
        return parsed && fits(*parsed) ? parsed : std::nullopt;
    };
    result.enabled = getFlag("Enabled");
    result.leftHanded = getFlag("LeftHanded");
    result.naturalScroll = getFlag("NaturalScroll");
    result.tapToClick = getFlag("TapToClick");
    result.tapAndDrag = getFlag("TapAndDrag");
    result.tapDragLock = getFlag("TapDragLock");
    result.middleEmulation = getFlag("MiddleButtonEmulation");
    result.leftMiddleRightTap = getFlag("LmrTapButtonMap");
    result.disableWhileTyping = getFlag("DisableWhileTyping");
    result.disableWithMouse = getFlag("DisableEventsOnExternalMouse");
    result.acceleration = getReal("PointerAcceleration", -1, 1);
    result.accelerationProfile = getNumber("PointerAccelerationProfile", [](uint32_t value) { return value == 1 || value == 2; });
    result.scrollMethod = getNumber("ScrollMethod", [](uint32_t value) { return value <= 2 || value == 4; });
    result.scrollButton = getNumber("ScrollButton", [](uint32_t value) { return value >= 1 && value <= 0xffff; });
    result.clickMethod = getNumber("ClickMethod", [](uint32_t value) { return value <= 2; });
    if (const auto factor = getReal("ScrollFactor", 0, 100); factor && *factor > 0) {
        result.scrollFactor = *factor;
    }
    result.mapToWorkspace = getFlag("MapToWorkspace");
    result.orientation = getNumber("Orientation", isOrientation);
    result.pressureMin = getReal("TabletToolPressureRangeMin", 0, 1);
    result.pressureMax = getReal("TabletToolPressureRangeMax", 0, 1);
    for (size_t index = 0; index < deviceTextKeys.size(); ++index) {
        if (auto value = get(deviceTextKeys[index]); value && validDeviceText(static_cast<DeviceText>(index), *value)) {
            result.texts[index] = std::move(value);
        }
    }
    return result;
}
}

double decimal(float value)
{
    std::array<char, 32> digits;
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value);
    double result = value;
    std::from_chars(digits.data(), end.ptr, result);
    return result;
}

std::optional<Rect> deviceArea(std::string_view text)
{
    std::array<double, 4> values;
    if (!numbers(text, values) || values[2] < 0 || values[3] < 0) {
        return std::nullopt;
    }
    return Rect{static_cast<float>(values[0]), static_cast<float>(values[1]), static_cast<float>(values[2]), static_cast<float>(values[3])};
}

bool validDeviceText(DeviceText which, std::string_view text)
{
    switch (which) {
    case DeviceText::OutputName:
        return text.size() <= 256 && std::ranges::none_of(text, [](unsigned char byte) { return byte < 32 || byte == 127; });
    case DeviceText::OutputArea:
    case DeviceText::InputArea:
        return deviceArea(text).has_value();
    case DeviceText::Calibration:
        return Calibration::from(text).has_value();
    case DeviceText::PressureCurve:
        return PressureCurve::from(text).has_value();
    case DeviceText::Count:
        break;
    }
    return false;
}

std::optional<Calibration> Calibration::from(std::string_view text)
{
    std::array<double, 16> values;
    if (!numbers(text, values)) {
        return std::nullopt;
    }
    Calibration result;
    for (size_t index = 0; index < result.cells.size(); ++index) {
        result.cells[index] = static_cast<float>(values[index / 3 * 4 + index % 3]);
    }
    return result;
}

std::string Calibration::text() const
{
    std::string result;
    for (size_t index = 0; index < cells.size(); ++index) {
        std::array<char, 32> digits;
        const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), cells[index] == 0 ? 0 : cells[index]);
        result.append(digits.data(), end.ptr);
        result += index % 3 == 2 ? ",0," : ",";
    }
    return result + "0,0,1,0,0,0,0,1";
}

Calibration Calibration::turned(uint32_t orientation) const
{
    const Calibration by = orientation == 1 ? Calibration{{0, -1, 1, 1, 0, 0}}
        : orientation == 4                 ? Calibration{{0, 1, 0, -1, 0, 1}}
        : orientation == 8                 ? Calibration{{-1, 0, 1, 0, -1, 1}}
                                           : Calibration{};
    Calibration result;
    for (size_t row = 0; row < 2; ++row) {
        const float *own = &cells[row * 3];
        for (size_t column = 0; column < 3; ++column) {
            result.cells[row * 3 + column] = own[0] * by.cells[column] + own[1] * by.cells[3 + column] + (column == 2 ? own[2] : 0);
        }
    }
    return result;
}

std::optional<PressureCurve> PressureCurve::from(std::string_view text)
{
    std::array<std::array<double, 2>, 2> points;
    for (auto &point : points) {
        const size_t end = text.find(';');
        if (!numbers(text.substr(0, end), point)) {
            return std::nullopt;
        }
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    const auto within = [](double value) { return std::clamp(value, 0.0, 1.0); };
    return PressureCurve{within(points[0][0]), within(points[0][1]), within(points[1][0]), within(points[1][1])};
}

double PressureCurve::at(double pressure) const
{
    const auto along = [](double t, double first, double second) {
        const double rest = 1 - t;
        return 3 * rest * rest * t * first + 3 * rest * t * t * second + t * t * t;
    };
    double low = 0;
    double high = 1;
    for (int step = 0; step < 40; ++step) {
        const double middle = (low + high) / 2;
        (along(middle, x1, x2) < pressure ? low : high) = middle;
    }
    return std::clamp(along((low + high) / 2, y1, y2), 0.0, 1.0);
}

KeyboardHabits KeyboardHabits::read(const Settings &layout, const Settings &input)
{
    KeyboardHabits result;
    result.model = layout.text("Layout", "Model").value_or("pc104");
    result.layouts = layout.text("Layout", "LayoutList").value_or("");
    result.variants = layout.text("Layout", "VariantList").value_or("");
    if (layout.flag("Layout", "ResetOldOptions", false)) {
        result.options = layout.text("Layout", "Options").value_or("");
    }
    if (const auto value = number<int>(input.text("Keyboard", "RepeatDelay").value_or("")); value && *value >= 1 && *value <= 10000) {
        result.delay = *value;
    }
    if (const auto value = real(input.text("Keyboard", "RepeatRate").value_or("")); value && *value >= 0 && *value <= 1000) {
        result.rate = static_cast<int>(std::ceil(*value));
    }
    const std::string repeat = input.text("Keyboard", "KeyRepeat").value_or("repeat");
    if (repeat != "repeat" && repeat != "accent") {
        result.rate = 0;
    }
    const std::string numLock = input.text("Keyboard", "NumLock").value_or("");
    if (numLock == "0") {
        result.numLock = true;
    } else if (numLock == "1") {
        result.numLock = false;
    }
    return result;
}

DeviceHabits DeviceHabits::read(const Settings &input, uint32_t capabilities, uint32_t vendor, uint32_t product, const std::string &name)
{
    const std::string own = "Libinput][" + std::to_string(vendor) + "][" + std::to_string(product) + "][" + name;
    const std::string usual = usualGroup(input, capabilities);
    return habitsFrom([&](const char *key) {
        const auto value = input.text(own, key);
        return value || ownOnly(key) ? value : input.text(usual, key);
    });
}

DeviceHabits DeviceHabits::usual(const Settings &input, uint32_t capabilities)
{
    const std::string usual = usualGroup(input, capabilities);
    return habitsFrom([&](const char *key) { return ownOnly(key) ? std::nullopt : input.text(usual, key); });
}
}

namespace kengine
{
bool validDeviceSysname(std::string_view sysname)
{
    return sysname.starts_with("event") && sysname.size() > 5 && sysname.size() <= 15
        && std::ranges::all_of(sysname.substr(5), [](char digit) { return digit >= '0' && digit <= '9'; });
}

bool DeviceProperty::accepts(DeviceSetting setting, float candidate) const
{
    if (!supported || !std::isfinite(candidate)) {
        return false;
    }
    switch (setting) {
    case DeviceSetting::Acceleration:
        return candidate >= -1 && candidate <= 1;
    case DeviceSetting::ScrollFactor:
        return candidate > 0 && candidate <= 100;
    case DeviceSetting::ScrollButton:
        return candidate >= 1 && candidate <= 65535 && std::floor(candidate) == candidate;
    case DeviceSetting::Orientation:
        return candidate >= 0 && isOrientation(static_cast<uint32_t>(std::min(candidate, 16.0f))) && std::floor(candidate) == candidate;
    case DeviceSetting::PressureMin:
    case DeviceSetting::PressureMax:
        return candidate >= 0 && candidate <= 1;
    case DeviceSetting::ScrollMethod:
    case DeviceSetting::ClickMethod:
        if (candidate == 0) {
            return true;
        }
        [[fallthrough]];
    case DeviceSetting::AccelerationProfile:
        return (candidate == 1 || candidate == 2 || candidate == 4)
            && (supported & static_cast<uint32_t>(candidate));
    default:
        return candidate == 0 || candidate == 1;
    }
}
}
