// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "habits.h"

#include <map>
#include <set>

namespace kengine
{
class InputDeviceWatch
{
public:
    virtual ~InputDeviceWatch() = default;
    virtual void added(const InputDevice &device) = 0;
    virtual void removed(std::string_view sysname) = 0;
    virtual void property(const InputDevice &device, size_t index) = 0;
    virtual void folded(bool on) = 0;
};

class InputDevices final : public InputDeviceObserver
{
public:
    void deviceAdded(InputDevice device) override;
    void deviceRemoved(std::string_view sysname) override;
    void watch(InputDeviceWatch &watch);
    void unwatch(InputDeviceWatch &watch);
    bool set(std::string_view sysname, uint32_t setting, float value);
    void fold(bool on);

private:
    std::map<std::string, InputDevice, std::less<>> m_devices;
    std::set<InputDeviceWatch *> m_watches;
    bool m_folded = false;
};
}
