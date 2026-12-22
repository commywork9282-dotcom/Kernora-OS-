// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "habits.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string_view>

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

std::string groupOf(DeviceKind kind)
{
    switch (kind) {
    case DeviceKind::Keyboard:
        return "Libinput][Defaults][Keyboard";
    case DeviceKind::Touchpad:
        return "Libinput][Defaults][Touchpad";
    case DeviceKind::Pointer:
        return "Libinput][Defaults][Pointer";
    case DeviceKind::Other:
        break;
    }
    return "Libinput][Defaults";
}

bool anyKey(const Settings &input, const std::string &group)
{
    for (const char *key : {"Enabled", "LeftHanded", "NaturalScroll", "TapToClick", "TapAndDrag", "TapDragLock",
                            "MiddleButtonEmulation", "LmrTapButtonMap", "DisableWhileTyping", "DisableEventsOnExternalMouse",
                            "PointerAcceleration", "PointerAccelerationProfile", "ScrollMethod", "ScrollButton",
                            "ClickMethod", "ScrollFactor"}) {
        if (input.text(group, key).has_value()) {
            return true;
        }
    }
    return false;
}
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

DeviceHabits DeviceHabits::read(const Settings &input, DeviceKind kind, uint32_t vendor, uint32_t product, const std::string &name)
{
    DeviceHabits result;
    const std::string own = "Libinput][" + std::to_string(vendor) + "][" + std::to_string(product) + "][" + name;
    std::string usual = groupOf(kind);
    if (kind == DeviceKind::Other || !anyKey(input, usual)) {
        usual = "Libinput][Defaults";
    }
    auto get = [&](const char *key) -> std::optional<std::string> {
        if (const auto value = input.text(own, key)) {
            return value;
        }
        return input.text(usual, key);
    };
    auto getFlag = [&](const char *key) -> std::optional<bool> {
        const auto value = get(key);
        return value ? flag(*value) : std::nullopt;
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
    if (const auto value = get("PointerAcceleration"); value) {
        const auto parsed = real(*value);
        if (parsed && *parsed >= -1 && *parsed <= 1) {
            result.acceleration = *parsed;
        }
    }
    if (const auto value = get("PointerAccelerationProfile"); value) {
        if (const auto parsed = number<uint32_t>(*value); parsed && *parsed >= 1 && *parsed <= 2) {
            result.accelerationProfile = *parsed;
        }
    }
    if (const auto value = get("ScrollMethod"); value) {
        if (const auto parsed = number<uint32_t>(*value); parsed && (*parsed == 0 || *parsed == 1 || *parsed == 2 || *parsed == 4)) {
            result.scrollMethod = *parsed;
        }
    }
    if (const auto value = get("ScrollButton"); value) {
        if (const auto parsed = number<uint32_t>(*value); parsed && *parsed >= 1 && *parsed <= 0xffff) {
            result.scrollButton = *parsed;
        }
    }
    if (const auto value = get("ClickMethod"); value) {
        if (const auto parsed = number<uint32_t>(*value); parsed && *parsed <= 2) {
            result.clickMethod = *parsed;
        }
    }
    if (const auto value = get("ScrollFactor"); value) {
        if (const auto parsed = real(*value); parsed && *parsed > 0 && *parsed <= 100) {
            result.scrollFactor = *parsed;
        }
    }
    return result;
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
