// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend.h"
#include "habits.h"
#include "server/gestures.h"
#include "server/tablets.h"

#include <libinput.h>
#include <sys/types.h>

#include <map>
#include <set>
#include <tuple>

struct udev;

namespace kengine::drm
{
class Session;

class Input
{
public:
    Input(Session &session, kengine::Loop &loop, BackendEvents &events);
    ~Input();

    bool start(udev *udev);
    void suspend();
    bool resume();
    bool owns(dev_t device) const;
    bool hasLid() const;

private:
    static int openDevice(const char *path, int flags, void *data);
    static void closeDevice(int fd, void *data);
    void dispatch(bool deliver);
    void event(libinput_event *event);
    void key(libinput_device *device, Nanoseconds time, uint32_t code, bool down);
    void cancelTouches();
    void configureDevice(libinput_device *device);
    void publishDevice(libinput_device *device);
    bool changeDevice(libinput_device *device, DeviceSetting setting, float value);
    bool changeDevice(libinput_device *device, DeviceText which, std::string_view text);
    bool calibrate(libinput_device *device);
    void mapTablet(libinput_device *device);
    void readTool(libinput_device *device, libinput_tablet_tool *tool);

    Session &m_session;
    kengine::Loop &m_loop;
    BackendEvents &m_events;
    libinput *m_input = nullptr;
    bool m_suspended = true;
    std::map<int, dev_t> m_devices;
    std::map<libinput_device *, std::set<uint32_t>> m_deviceKeys;
    std::map<uint32_t, unsigned> m_keys;
    std::set<uint32_t> m_consoleKeys;
    std::set<libinput_device *> m_lids;
    struct Known {
        uint32_t capabilities = 0;
        uint32_t sendMode = 0;
        double scrollFactor = 1;
        DeviceMapping mapping{};
        Calibration calibration{};
        uint32_t orientation = 0;
        PressureCurve curve{};
        double pressureMin = 0;
        double pressureMax = 1;
        DeviceTexts texts{};
        DeviceHabits usual{};
    };
    std::map<libinput_device *, Known> m_known;
    std::map<const libinput_device_group *, uint32_t> m_groups;
    std::set<uint32_t> m_buttons;
    std::set<int32_t> m_touches;
    libinput_device *m_gestureDevice = nullptr;
    Gesture m_gesture;
    void gesture(libinput_event *event);
    void cancelGesture(Nanoseconds time);
    struct InputTablet {
        uint32_t id = 0;
        uint32_t group = 0;
        std::map<std::tuple<uint32_t, uint64_t, uint64_t>, uint32_t> tools;
    };
    std::map<libinput_device *, InputTablet> m_tablets;
    uint32_t m_lastTabletDevice = 0;
    uint32_t m_lastTabletTool = 0;
    void addTablet(libinput_device *device);
    void removeTablet(libinput_device *device);
    void tablet(libinput_event *event);
};
}
