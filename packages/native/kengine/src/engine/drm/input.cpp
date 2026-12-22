// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input.h"
#include "server/idle.h"

#include "choices.h"
#include "session.h"

#include <linux/input-event-codes.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <limits>
#include <utility>

namespace kengine::drm
{
namespace
{
Nanoseconds nanos(uint64_t micros)
{
    return micros <= uint64_t{std::numeric_limits<Nanoseconds>::max()} / 1000
        ? static_cast<Nanoseconds>(micros * 1000) : monotonicNow();
}

bool representable(double value)
{
    return std::isfinite(value) && std::abs(value) <= std::numeric_limits<float>::max();
}
}

Input::Input(Session &session, Loop &loop, BackendEvents &events)
    : m_session(session), m_loop(loop), m_events(events)
{
}

Input::~Input()
{
    if (m_input) {
        m_loop.forget(libinput_get_fd(m_input));
        libinput_unref(m_input);
    }
}

bool Input::start(udev *udev)
{
    static const libinput_interface interface = {openDevice, closeDevice};
    m_input = libinput_udev_create_context(&interface, this, udev);
    if (!m_input || libinput_udev_assign_seat(m_input, m_session.seat().c_str()) < 0) {
        return false;
    }
    if (!m_loop.watch(libinput_get_fd(m_input), EPOLLIN, [this](uint32_t) {
            if (!m_suspended) {
                dispatch(true);
            }
        })) {
        return false;
    }
    m_suspended = false;
    dispatch(false);
    return true;
}

int Input::openDevice(const char *path, int, void *data)
{
    auto &self = *static_cast<Input *>(data);
    struct stat info{};
    if (stat(path, &info) < 0) {
        return -errno;
    }
    if (!S_ISCHR(info.st_mode)) {
        return -ENODEV;
    }
    bool paused = false;
    auto fd = self.m_session.take(info.st_rdev, paused);
    if (!fd) {
        return -EACCES;
    }
    if (paused) {
        self.m_session.release(info.st_rdev);
        return -EACCES;
    }
    self.m_devices.emplace(fd.get(), info.st_rdev);
    return fd.release();
}

void Input::closeDevice(int fd, void *data)
{
    auto &self = *static_cast<Input *>(data);
    const auto item = self.m_devices.find(fd);
    close(fd);
    if (item != self.m_devices.end()) {
        self.m_session.release(item->second);
        self.m_devices.erase(item);
    }
}

bool Input::owns(dev_t device) const
{
    return std::any_of(m_devices.begin(), m_devices.end(), [device](const auto &item) {
        return item.second == device;
    });
}

void Input::suspend()
{
    if (m_suspended) {
        return;
    }
    m_suspended = true;
    const auto now = monotonicNow();
    for (const auto &[code, count] : std::exchange(m_keys, {})) {
        if (!m_consoleKeys.contains(code)) {
            m_events.keyChanged(now, code, false);
        }
    }
    for (const auto button : std::exchange(m_buttons, {})) {
        m_events.pointerButton(now, button, false);
    }
    m_consoleKeys.clear();
    m_deviceKeys.clear();
    cancelTouches();
    libinput_suspend(m_input);
    dispatch(false);
}

bool Input::resume()
{
    if (!m_suspended) {
        return true;
    }
    if (libinput_resume(m_input) < 0) {
        return false;
    }
    m_suspended = false;
    dispatch(false);
    return true;
}

void Input::dispatch(bool deliver)
{
    if (libinput_dispatch(m_input) < 0) {
        return;
    }
    while (auto *next = libinput_get_event(m_input)) {
        if (deliver || libinput_event_get_type(next) == LIBINPUT_EVENT_DEVICE_ADDED) {
            event(next);
        }
        libinput_event_destroy(next);
    }
}

bool Input::hasLid() const
{
    return !m_lids.empty();
}

void Input::key(libinput_device *device, Nanoseconds time, uint32_t code, bool down)
{
    if (code == KEY_RESERVED || code > KEY_MAX) {
        return;
    }
    if (!down) {
        const auto deviceKeys = m_deviceKeys.find(device);
        if (deviceKeys == m_deviceKeys.end() || !deviceKeys->second.erase(code)) {
            return;
        }
        auto count = m_keys.find(code);
        if (--count->second == 0) {
            m_keys.erase(count);
            if (!m_consoleKeys.erase(code)) {
                m_events.keyChanged(time, code, false);
            }
        }
        return;
    }
    if (!m_deviceKeys[device].insert(code).second || m_keys[code]++ != 0) {
        return;
    }
    const unsigned console = consoleNumber(code, m_keys.contains(KEY_LEFTCTRL) || m_keys.contains(KEY_RIGHTCTRL),
                                           m_keys.contains(KEY_LEFTALT) || m_keys.contains(KEY_RIGHTALT),
                                           m_keys.contains(KEY_LEFTSHIFT) || m_keys.contains(KEY_RIGHTSHIFT));
    if (console) {
        m_consoleKeys.insert(code);
        m_session.switchTo(console);
    } else {
        m_events.keyChanged(time, code, true);
    }
}

void Input::cancelTouches()
{
    if (!m_touches.empty()) {
        m_touches.clear();
        m_events.touchCancelled();
    }
}

void Input::event(libinput_event *event)
{
    auto *device = libinput_event_get_device(event);
    const auto type = libinput_event_get_type(event);
    switch (type) {
    case LIBINPUT_EVENT_DEVICE_ADDED:
        if (libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_SWITCH) && libinput_device_switch_has_switch(device, LIBINPUT_SWITCH_LID) == 1) {
            m_lids.insert(device);
        }
        if (libinput_device_config_tap_get_finger_count(device) > 0) {
            libinput_device_config_tap_set_enabled(device, LIBINPUT_CONFIG_TAP_ENABLED);
            if (libinput_device_config_scroll_has_natural_scroll(device)) {
                libinput_device_config_scroll_set_natural_scroll_enabled(device, 1);
            }
        }
        break;
    case LIBINPUT_EVENT_DEVICE_REMOVED:
        m_lids.erase(device);
        if (const auto item = m_deviceKeys.find(device); item != m_deviceKeys.end()) {
            const auto time = monotonicNow();
            while (!item->second.empty()) {
                key(device, time, *item->second.begin(), false);
            }
            m_deviceKeys.erase(item);
        }
        break;
    case LIBINPUT_EVENT_KEYBOARD_KEY: {
        auto *keyboard = libinput_event_get_keyboard_event(event);
        key(device, nanos(libinput_event_keyboard_get_time_usec(keyboard)),
            libinput_event_keyboard_get_key(keyboard),
            libinput_event_keyboard_get_key_state(keyboard) == LIBINPUT_KEY_STATE_PRESSED);
        break;
    }
    case LIBINPUT_EVENT_POINTER_MOTION:
    case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE:
    case LIBINPUT_EVENT_POINTER_BUTTON:
    case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
    case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
    case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS: {
        auto *pointer = libinput_event_get_pointer_event(event);
        const auto time = nanos(libinput_event_pointer_get_time_usec(pointer));
        if (type == LIBINPUT_EVENT_POINTER_MOTION) {
            const double dx = libinput_event_pointer_get_dx(pointer);
            const double dy = libinput_event_pointer_get_dy(pointer);
            if (representable(dx) && representable(dy)) {
                m_events.pointerMoved(time, dx, dy);
            }
        } else if (type == LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE) {
            const double x = libinput_event_pointer_get_absolute_x_transformed(pointer, 1);
            const double y = libinput_event_pointer_get_absolute_y_transformed(pointer, 1);
            if (std::isfinite(x) && std::isfinite(y)) {
                m_events.pointerPlaced(time, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
            }
        } else if (type == LIBINPUT_EVENT_POINTER_BUTTON) {
            const uint32_t button = libinput_event_pointer_get_button(pointer);
            if (button == KEY_RESERVED || button > KEY_MAX) {
                break;
            }
            const bool pressed = libinput_event_pointer_get_button_state(pointer) == LIBINPUT_BUTTON_STATE_PRESSED;
            const unsigned count = libinput_event_pointer_get_seat_button_count(pointer);
            if (pressed && count == 1 && m_buttons.insert(button).second) {
                m_events.pointerButton(time, button, true);
            } else if (!pressed && count == 0 && m_buttons.erase(button)) {
                m_events.pointerButton(time, button, false);
            }
        } else {
            const auto source = type == LIBINPUT_EVENT_POINTER_SCROLL_WHEEL ? AxisSource::Wheel :
                type == LIBINPUT_EVENT_POINTER_SCROLL_FINGER ? AxisSource::Finger : AxisSource::Continuous;
            for (const auto axis : {LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL}) {
                if (!libinput_event_pointer_has_axis(pointer, axis)) {
                    continue;
                }
                const double value = libinput_event_pointer_get_scroll_value(pointer, axis);
                const double v120 = source == AxisSource::Wheel
                    ? libinput_event_pointer_get_scroll_value_v120(pointer, axis) : 0;
                if (representable(value)) {
                    m_events.pointerAxis(time, axis == LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL,
                                         value, wheelSteps(v120, source), source);
                }
            }
        }
        break;
    }
    case LIBINPUT_EVENT_TOUCH_DOWN:
    case LIBINPUT_EVENT_TOUCH_MOTION:
    case LIBINPUT_EVENT_TOUCH_UP: {
        auto *touch = libinput_event_get_touch_event(event);
        const auto time = nanos(libinput_event_touch_get_time_usec(touch));
        const auto slot = libinput_event_touch_get_seat_slot(touch);
        if (slot < 0) {
            break;
        }
        if (type == LIBINPUT_EVENT_TOUCH_UP) {
            if (m_touches.erase(slot)) {
                m_events.touchUp(time, slot);
            }
            break;
        }
        const double x = libinput_event_touch_get_x_transformed(touch, 1);
        const double y = libinput_event_touch_get_y_transformed(touch, 1);
        if (!std::isfinite(x) || !std::isfinite(y)) {
            break;
        }
        if (type == LIBINPUT_EVENT_TOUCH_DOWN && m_touches.insert(slot).second) {
            m_events.touchDown(time, slot, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
        } else if (type == LIBINPUT_EVENT_TOUCH_MOTION && m_touches.contains(slot)) {
            m_events.touchMoved(time, slot, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
        }
        break;
    }
    case LIBINPUT_EVENT_SWITCH_TOGGLE: {
        auto *toggle = libinput_event_get_switch_event(event);
        if (libinput_event_switch_get_switch(toggle) == LIBINPUT_SWITCH_LID
            && libinput_event_switch_get_switch_state(toggle) == LIBINPUT_SWITCH_STATE_OFF) {
            if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
                activity->lidOpened();
            }
        }
        break;
    }
    case LIBINPUT_EVENT_TABLET_TOOL_AXIS:
    case LIBINPUT_EVENT_TABLET_TOOL_PROXIMITY:
    case LIBINPUT_EVENT_TABLET_TOOL_TIP:
    case LIBINPUT_EVENT_TABLET_TOOL_BUTTON:
    case LIBINPUT_EVENT_TABLET_PAD_BUTTON:
    case LIBINPUT_EVENT_TABLET_PAD_RING:
    case LIBINPUT_EVENT_TABLET_PAD_STRIP:
    case LIBINPUT_EVENT_TABLET_PAD_KEY:
        if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
            activity->tabletActivity();
        }
        break;
    case LIBINPUT_EVENT_TOUCH_CANCEL:
        cancelTouches();
        break;
    default:
        break;
    }
}
}
