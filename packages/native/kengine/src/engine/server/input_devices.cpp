// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_devices.h"

#include <algorithm>
#include <iconv.h>
#include <utility>

namespace kengine
{
namespace
{
bool validName(std::string_view name)
{
    if (name.empty() || name.size() > 1024 || std::ranges::any_of(name, [](unsigned char byte) { return byte < 32 || byte == 127; })) {
        return false;
    }
    const iconv_t converter = iconv_open("UTF-8", "UTF-8");
    if (converter == reinterpret_cast<iconv_t>(-1)) {
        return false;
    }
    std::array<char, 1024> output;
    char *source = const_cast<char *>(name.data());
    char *target = output.data();
    size_t count = name.size();
    size_t room = output.size();
    const auto result = iconv(converter, &source, &count, &target, &room);
    iconv_close(converter);
    return result != size_t(-1) && count == 0;
}
}

void InputDevices::deviceAdded(InputDevice device)
{
    if (!validDeviceSysname(device.sysname) || !validName(device.name) || m_devices.size() >= 128) {
        return;
    }
    const auto [entry, inserted] = m_devices.try_emplace(device.sysname, std::move(device));
    if (inserted) {
        for (auto *watch : m_watches) {
            watch->added(entry->second);
        }
    }
}

void InputDevices::deviceRemoved(std::string_view sysname)
{
    const auto entry = m_devices.find(sysname);
    if (entry == m_devices.end()) {
        return;
    }
    for (auto *watch : m_watches) {
        watch->removed(entry->first);
    }
    m_devices.erase(entry);
}

void InputDevices::watch(InputDeviceWatch &watch)
{
    m_watches.insert(&watch);
    for (const auto &[name, device] : m_devices) {
        watch.added(device);
    }
    if (m_folded) {
        watch.folded(true);
    }
}

void InputDevices::fold(bool on)
{
    if (std::exchange(m_folded, on) != on) {
        for (auto *watch : m_watches) {
            watch->folded(on);
        }
    }
}

bool InputDevices::has(uint32_t capability) const
{
    return std::ranges::any_of(m_devices, [&](const auto &each) { return (each.second.capabilities & capability) != 0; });
}

void InputDevices::unwatch(InputDeviceWatch &watch)
{
    m_watches.erase(&watch);
}

bool InputDevices::set(std::string_view sysname, uint32_t index, float value)
{
    const auto entry = m_devices.find(sysname);
    if (entry == m_devices.end() || index >= entry->second.properties.size()) {
        return false;
    }
    auto &device = entry->second;
    auto &property = device.properties[index];
    const auto setting = static_cast<DeviceSetting>(index);
    if (!property.accepts(setting, value) || !device.apply || !device.apply(setting, value)) {
        return false;
    }
    property.value = value;
    for (auto *watch : m_watches) {
        watch->property(device, index);
    }
    return true;
}

bool InputDevices::setText(std::string_view sysname, uint32_t index, std::string_view value)
{
    const auto entry = m_devices.find(sysname);
    if (entry == m_devices.end() || index >= entry->second.texts.size()) {
        return false;
    }
    auto &device = entry->second;
    auto &property = device.texts[index];
    const auto which = static_cast<DeviceText>(index);
    if (!property.supported || !validDeviceText(which, value) || !device.applyText || !device.applyText(which, value)) {
        return false;
    }
    property.value = value;
    for (auto *watch : m_watches) {
        watch->text(device, index);
    }
    return true;
}

void InputDevices::deviceSupports(std::string_view sysname, DeviceSetting setting, uint32_t supported)
{
    const auto entry = m_devices.find(sysname);
    const auto index = static_cast<size_t>(setting);
    if (entry == m_devices.end() || index >= entry->second.properties.size() || std::exchange(entry->second.properties[index].supported, supported) == supported) {
        return;
    }
    for (auto *watch : m_watches) {
        watch->property(entry->second, index);
    }
}
}
