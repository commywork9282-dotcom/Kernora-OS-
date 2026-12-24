// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input.h"
#include "habits.h"
#include "server/idle.h"

#include "choices.h"
#include "session.h"

#include <libudev.h>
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

uint32_t capabilitiesOf(libinput_device *device)
{
    uint32_t result = 0;
    for (const auto &[type, flag] : std::array{
             std::pair{LIBINPUT_DEVICE_CAP_KEYBOARD, DeviceKeyboard},
             std::pair{LIBINPUT_DEVICE_CAP_POINTER, DevicePointer},
             std::pair{LIBINPUT_DEVICE_CAP_TOUCH, DeviceTouch},
             std::pair{LIBINPUT_DEVICE_CAP_TABLET_TOOL, DeviceTabletTool},
             std::pair{LIBINPUT_DEVICE_CAP_TABLET_PAD, DeviceTabletPad},
             std::pair{LIBINPUT_DEVICE_CAP_GESTURE, DeviceGesture},
             std::pair{LIBINPUT_DEVICE_CAP_SWITCH, DeviceSwitch}}) {
        if (libinput_device_has_capability(device, type)) {
            result |= flag;
        }
    }
    if (result & DeviceSwitch) {
        result |= (libinput_device_switch_has_switch(device, LIBINPUT_SWITCH_LID) == 1 ? DeviceLid : 0u)
            | (libinput_device_switch_has_switch(device, LIBINPUT_SWITCH_TABLET_MODE) == 1 ? DeviceFold : 0u);
    }
    if (udev_device *node = libinput_device_get_udev_device(device)) {
        if (udev_device_has_tag(node, "kwin-ignore-tablet-mode") == 1) {
            result |= DeviceBystander;
        }
        if ((result & DevicePointer) && udev_device_get_property_value(node, "ID_INPUT_TOUCHPAD")
            && !(result & (DeviceKeyboard | DeviceTouch | DeviceTabletPad | DeviceTabletTool))) {
            result |= DeviceTouchpad;
        }
        udev_device_unref(node);
    }
    const auto row = [device](uint32_t first, uint32_t last) {
        for (uint32_t key = first; key <= last; ++key) {
            if (libinput_device_keyboard_has_key(device, key) == 0) {
                return false;
            }
        }
        return true;
    };
    if ((result & DeviceKeyboard) && row(KEY_1, KEY_0) && row(KEY_Q, KEY_P) && row(KEY_A, KEY_L) && row(KEY_Z, KEY_M)) {
        result |= DeviceAlphaKeyboard;
    }
    return result;
}

DeviceTexts usualTexts(libinput_device *device, const DeviceHabits &usual)
{
    Calibration still;
    libinput_device_config_calibration_get_default_matrix(device, still.cells.data());
    const auto &matrix = usual.texts[static_cast<size_t>(DeviceText::Calibration)];
    return {"", "0,0,1,1", "0,0,1,1", matrix.value_or(still.text()), "0,0;1,1;"};
}
}

Input::Input(Session &session, Loop &loop, BackendEvents &events)
    : m_session(session), m_loop(loop), m_events(events)
{
}

Input::~Input()
{
    if (m_input) {
        if (auto *observer = dynamic_cast<InputDeviceObserver *>(&m_events)) {
            for (const auto &[device, known] : m_known) {
                observer->deviceRemoved(libinput_device_get_sysname(device));
            }
        }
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
    cancelGesture(now);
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
        const auto type = libinput_event_get_type(next);
        if (deliver || type == LIBINPUT_EVENT_DEVICE_ADDED || type == LIBINPUT_EVENT_DEVICE_REMOVED) {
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

void Input::configureDevice(libinput_device *device)
{
    Known &known = m_known.insert_or_assign(device, Known{}).first->second;
    known.capabilities = capabilitiesOf(device);
    known.sendMode = libinput_device_config_send_events_get_mode(device);
    const auto settings = Settings::read(Settings::places("kcminputrc"));
    const auto habits = DeviceHabits::read(settings, known.capabilities, libinput_device_get_id_vendor(device),
                                           libinput_device_get_id_product(device), libinput_device_get_name(device));
    known.usual = DeviceHabits::usual(settings, known.capabilities);
    const auto apply = [this, device](DeviceSetting setting, auto value) {
        if (value) {
            changeDevice(device, setting, static_cast<float>(*value));
        }
    };
    const bool taps = libinput_device_config_tap_get_finger_count(device) > 0;
    apply(DeviceSetting::TapToClick, taps ? std::optional(habits.tapToClick.value_or(true)) : habits.tapToClick);
    apply(DeviceSetting::NaturalScroll, habits.naturalScroll);
    apply(DeviceSetting::TapAndDrag, habits.tapAndDrag);
    apply(DeviceSetting::TapDragLock, habits.tapDragLock);
    apply(DeviceSetting::LmrTapButtonMap, habits.leftMiddleRightTap);
    apply(DeviceSetting::LeftHanded, habits.leftHanded);
    apply(DeviceSetting::MiddleEmulation, habits.middleEmulation);
    apply(DeviceSetting::DisableWhileTyping, habits.disableWhileTyping);
    apply(DeviceSetting::AccelerationProfile, habits.accelerationProfile);
    apply(DeviceSetting::Acceleration, habits.acceleration);
    apply(DeviceSetting::ClickMethod, habits.clickMethod);
    apply(DeviceSetting::ScrollMethod, habits.scrollMethod);
    apply(DeviceSetting::ScrollButton, habits.scrollButton);
    apply(DeviceSetting::Enabled, habits.enabled);
    apply(DeviceSetting::DisableWithMouse, habits.disableWithMouse);
    changeDevice(device, DeviceSetting::ScrollFactor, habits.scrollFactor);
    apply(DeviceSetting::MapToWorkspace, habits.mapToWorkspace);
    apply(DeviceSetting::PressureMin, habits.pressureMin);
    apply(DeviceSetting::PressureMax, habits.pressureMax);
    apply(DeviceSetting::Orientation, habits.orientation);
    known.texts = usualTexts(device, known.usual);
    for (size_t index = 0; index < known.texts.size(); ++index) {
        changeDevice(device, static_cast<DeviceText>(index), habits.texts[index].value_or(known.texts[index]));
    }
}

void Input::publishDevice(libinput_device *device)
{
    auto *observer = dynamic_cast<InputDeviceObserver *>(&m_events);
    if (!observer) {
        return;
    }
    const Known &known = m_known.at(device);
    const DeviceHabits &usual = known.usual;
    InputDevice info;
    info.sysname = libinput_device_get_sysname(device);
    info.name = libinput_device_get_name(device);
    info.vendor = libinput_device_get_id_vendor(device);
    info.product = libinput_device_get_id_product(device);
    info.taps = std::max(0, libinput_device_config_tap_get_finger_count(device));
    info.capabilities = known.capabilities;
    info.padButtons = libinput_device_tablet_pad_get_num_buttons(device);
    const auto *group = libinput_device_get_device_group(device);
    info.group = m_groups.try_emplace(group, m_groups.size() + 1).first->second;
    double wide = 0;
    double high = 0;
    if (libinput_device_get_size(device, &wide, &high) == 0) {
        info.millimetres = {static_cast<float>(wide), static_cast<float>(high)};
    }
    const std::array buttons{BTN_LEFT, BTN_RIGHT, BTN_MIDDLE, BTN_SIDE, BTN_EXTRA, BTN_FORWARD, BTN_BACK, BTN_TASK};
    for (size_t index = 0; index < buttons.size(); ++index) {
        if (libinput_device_pointer_has_button(device, buttons[index]) == 1) {
            info.buttons |= 1u << index;
        }
    }

    auto property = [&info](DeviceSetting setting, uint32_t supported, float value, float fallback) {
        info.properties[static_cast<size_t>(setting)] = {value, fallback, supported};
    };
    const uint32_t modes = libinput_device_config_send_events_get_modes(device);
    const uint32_t defaultMode = libinput_device_config_send_events_get_default_mode(device);
    constexpr auto disabled = LIBINPUT_CONFIG_SEND_EVENTS_DISABLED;
    constexpr auto external = LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE;
    const bool pointer = info.capabilities & DevicePointer;
    const bool tap = info.taps > 0;
    property(DeviceSetting::Enabled, modes & disabled, !(known.sendMode & disabled), usual.enabled.value_or(!(defaultMode & disabled)));
    property(DeviceSetting::DisableWithMouse, modes & external, (known.sendMode & external) != 0,
             usual.disableWithMouse.value_or((defaultMode & external) != 0));
    property(DeviceSetting::LeftHanded, libinput_device_config_left_handed_is_available(device), libinput_device_config_left_handed_get(device),
             usual.leftHanded.value_or(libinput_device_config_left_handed_get_default(device)));
    property(DeviceSetting::NaturalScroll, libinput_device_config_scroll_has_natural_scroll(device),
             libinput_device_config_scroll_get_natural_scroll_enabled(device),
             usual.naturalScroll.value_or(libinput_device_config_scroll_get_default_natural_scroll_enabled(device)));
    property(DeviceSetting::TapToClick, tap, libinput_device_config_tap_get_enabled(device), usual.tapToClick.value_or(true));
    property(DeviceSetting::TapAndDrag, tap, libinput_device_config_tap_get_drag_enabled(device), usual.tapAndDrag.value_or(true));
    property(DeviceSetting::TapDragLock, tap, libinput_device_config_tap_get_drag_lock_enabled(device),
             usual.tapDragLock.value_or(libinput_device_config_tap_get_default_drag_lock_enabled(device)));
    property(DeviceSetting::LmrTapButtonMap, info.taps > 1,
             libinput_device_config_tap_get_button_map(device) == LIBINPUT_CONFIG_TAP_MAP_LMR,
             usual.leftMiddleRightTap.value_or(libinput_device_config_tap_get_default_button_map(device) == LIBINPUT_CONFIG_TAP_MAP_LMR));
    property(DeviceSetting::MiddleEmulation, libinput_device_config_middle_emulation_is_available(device),
             libinput_device_config_middle_emulation_get_enabled(device),
             usual.middleEmulation.value_or(libinput_device_config_middle_emulation_get_default_enabled(device)));
    property(DeviceSetting::DisableWhileTyping, libinput_device_config_dwt_is_available(device), libinput_device_config_dwt_get_enabled(device),
             usual.disableWhileTyping.value_or(libinput_device_config_dwt_get_default_enabled(device)));
    property(DeviceSetting::Acceleration, libinput_device_config_accel_is_available(device), libinput_device_config_accel_get_speed(device),
             usual.acceleration.value_or(libinput_device_config_accel_get_default_speed(device)));
    property(DeviceSetting::AccelerationProfile, libinput_device_config_accel_get_profiles(device) & 3,
             libinput_device_config_accel_get_profile(device),
             usual.accelerationProfile.value_or(libinput_device_config_accel_get_default_profile(device)));
    const uint32_t scroll = libinput_device_config_scroll_get_methods(device);
    property(DeviceSetting::ScrollMethod, scroll, libinput_device_config_scroll_get_method(device),
             usual.scrollMethod.value_or(libinput_device_config_scroll_get_default_method(device)));
    property(DeviceSetting::ScrollButton, scroll & LIBINPUT_CONFIG_SCROLL_ON_BUTTON_DOWN,
             libinput_device_config_scroll_get_button(device), libinput_device_config_scroll_get_default_button(device));
    property(DeviceSetting::ClickMethod, libinput_device_config_click_get_methods(device), libinput_device_config_click_get_method(device),
             usual.clickMethod.value_or(libinput_device_config_click_get_default_method(device)));
    property(DeviceSetting::ScrollFactor, pointer, known.scrollFactor, usual.scrollFactor);
    const bool matrix = libinput_device_config_calibration_has_matrix(device);
    property(DeviceSetting::MapToWorkspace, 1, known.mapping.wholeDesktop, usual.mapToWorkspace.value_or(false));
    property(DeviceSetting::Orientation, matrix, known.orientation, usual.orientation.value_or(0));
    property(DeviceSetting::PressureMin, 1, known.pressureMin, 0);
    property(DeviceSetting::PressureMax, 1, known.pressureMax, 1);
    const DeviceTexts texts = usualTexts(device, usual);
    for (size_t index = 0; index < texts.size(); ++index) {
        info.texts[index] = {known.texts[index], texts[index], static_cast<DeviceText>(index) != DeviceText::Calibration || matrix};
    }
    info.apply = [this, device](DeviceSetting setting, float value) { return changeDevice(device, setting, value); };
    info.applyText = [this, device](DeviceText which, std::string_view text) { return changeDevice(device, which, text); };
    observer->deviceAdded(std::move(info));
}

bool Input::calibrate(libinput_device *device)
{
    const Known &known = m_known.at(device);
    const Calibration whole = known.calibration.turned(known.orientation);
    return libinput_device_config_calibration_set_matrix(device, whole.cells.data()) == LIBINPUT_CONFIG_STATUS_SUCCESS;
}

void Input::mapTablet(libinput_device *device)
{
    if (const auto tablet = m_tablets.find(device); tablet != m_tablets.end()) {
        if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
            activity->tabletMapped(tablet->second.id, m_known.at(device).mapping);
        }
    }
}

void Input::readTool(libinput_device *device, libinput_tablet_tool *tool)
{
    if (!libinput_tablet_tool_config_pressure_range_is_available(tool)) {
        return;
    }
    const Known &known = m_known.at(device);
    libinput_tablet_tool_config_pressure_range_set(tool, known.pressureMin, known.pressureMax);
    if (auto *observer = dynamic_cast<InputDeviceObserver *>(&m_events)) {
        observer->deviceSupports(libinput_device_get_sysname(device), DeviceSetting::PressureMin, 3);
    }
}

bool Input::changeDevice(libinput_device *device, DeviceText which, std::string_view text)
{
    if (!validDeviceText(which, text)) {
        return false;
    }
    Known &known = m_known.at(device);
    switch (which) {
    case DeviceText::OutputName:
        known.mapping.output = text;
        mapTablet(device);
        break;
    case DeviceText::OutputArea:
        known.mapping.area = *deviceArea(text);
        mapTablet(device);
        break;
    case DeviceText::InputArea: {
        const Rect area = *deviceArea(text);
        const libinput_config_area_rectangle corners{area.x, area.y, double{area.x} + area.width, double{area.y} + area.height};
        libinput_device_config_area_set_rectangle(device, &corners);
        break;
    }
    case DeviceText::Calibration: {
        if (!libinput_device_config_calibration_has_matrix(device)) {
            return false;
        }
        const Calibration before = std::exchange(known.calibration, *Calibration::from(text));
        if (!calibrate(device)) {
            known.calibration = before;
            return false;
        }
        break;
    }
    case DeviceText::PressureCurve:
        known.curve = *PressureCurve::from(text);
        break;
    case DeviceText::Count:
        return false;
    }
    known.texts[static_cast<size_t>(which)] = text;
    return true;
}

bool Input::changeDevice(libinput_device *device, DeviceSetting setting, float value)
{
    const bool on = value != 0;
    constexpr auto success = LIBINPUT_CONFIG_STATUS_SUCCESS;
    switch (setting) {
    case DeviceSetting::Enabled:
    case DeviceSetting::DisableWithMouse: {
        const uint32_t flag = setting == DeviceSetting::Enabled ? LIBINPUT_CONFIG_SEND_EVENTS_DISABLED
                                                                 : LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE;
        const auto current = m_known.at(device).sendMode;
        const bool set = setting == DeviceSetting::Enabled ? !on : on;
        const uint32_t next = set ? current | flag : current & ~flag;
        if (libinput_device_config_send_events_set_mode(device, next) != success) {
            return false;
        }
        m_known.at(device).sendMode = next;
        return true;
    }
    case DeviceSetting::LeftHanded:
        return libinput_device_config_left_handed_set(device, on) == success;
    case DeviceSetting::NaturalScroll:
        return libinput_device_config_scroll_set_natural_scroll_enabled(device, on) == success;
    case DeviceSetting::TapToClick:
        return libinput_device_config_tap_set_enabled(device, on ? LIBINPUT_CONFIG_TAP_ENABLED : LIBINPUT_CONFIG_TAP_DISABLED) == success;
    case DeviceSetting::TapAndDrag:
        return libinput_device_config_tap_set_drag_enabled(device, on ? LIBINPUT_CONFIG_DRAG_ENABLED : LIBINPUT_CONFIG_DRAG_DISABLED) == success;
    case DeviceSetting::TapDragLock:
        return libinput_device_config_tap_set_drag_lock_enabled(device, on ? LIBINPUT_CONFIG_DRAG_LOCK_ENABLED : LIBINPUT_CONFIG_DRAG_LOCK_DISABLED) == success;
    case DeviceSetting::LmrTapButtonMap:
        return libinput_device_config_tap_set_button_map(device, on ? LIBINPUT_CONFIG_TAP_MAP_LMR : LIBINPUT_CONFIG_TAP_MAP_LRM) == success;
    case DeviceSetting::MiddleEmulation:
        return libinput_device_config_middle_emulation_set_enabled(device, on ? LIBINPUT_CONFIG_MIDDLE_EMULATION_ENABLED : LIBINPUT_CONFIG_MIDDLE_EMULATION_DISABLED) == success;
    case DeviceSetting::DisableWhileTyping:
        return libinput_device_config_dwt_set_enabled(device, on ? LIBINPUT_CONFIG_DWT_ENABLED : LIBINPUT_CONFIG_DWT_DISABLED) == success;
    case DeviceSetting::Acceleration:
        return libinput_device_config_accel_set_speed(device, value) == success;
    case DeviceSetting::AccelerationProfile:
        return libinput_device_config_accel_set_profile(device, static_cast<libinput_config_accel_profile>(value)) == success;
    case DeviceSetting::ScrollMethod:
        return libinput_device_config_scroll_set_method(device, static_cast<libinput_config_scroll_method>(value)) == success;
    case DeviceSetting::ScrollButton: {
        const auto button = static_cast<uint32_t>(value);
        return (!button || libinput_device_pointer_has_button(device, button) == 1)
            && libinput_device_config_scroll_set_button(device, button) == success;
    }
    case DeviceSetting::ClickMethod:
        return libinput_device_config_click_set_method(device, static_cast<libinput_config_click_method>(value)) == success;
    case DeviceSetting::ScrollFactor:
        m_known.at(device).scrollFactor = value;
        return true;
    case DeviceSetting::MapToWorkspace:
        m_known.at(device).mapping.wholeDesktop = on;
        mapTablet(device);
        return true;
    case DeviceSetting::Orientation: {
        if (!libinput_device_config_calibration_has_matrix(device)) {
            return false;
        }
        Known &known = m_known.at(device);
        const uint32_t before = std::exchange(known.orientation, static_cast<uint32_t>(value));
        if (!calibrate(device)) {
            known.orientation = before;
            return false;
        }
        return true;
    }
    case DeviceSetting::PressureMin:
        m_known.at(device).pressureMin = decimal(value);
        return true;
    case DeviceSetting::PressureMax:
        m_known.at(device).pressureMax = decimal(value);
        return true;
    case DeviceSetting::Count:
        return false;
    }
    return false;
}

void Input::cancelGesture(Nanoseconds time)
{
    if (std::exchange(m_gestureDevice, nullptr)) {
        if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
            activity->pointerGesture({time, m_gesture.kind, GesturePhase::Cancel, m_gesture.fingers});
        }
    }
}

void Input::gesture(libinput_event *event)
{
    auto *activity = dynamic_cast<SeatActivity *>(&m_events);
    if (!activity) {
        return;
    }
    auto *device = libinput_event_get_device(event);
    auto *data = libinput_event_get_gesture_event(event);
    const auto time = nanos(libinput_event_gesture_get_time_usec(data));
    const auto type = libinput_event_get_type(event);
    const auto kind = type == LIBINPUT_EVENT_GESTURE_HOLD_BEGIN || type == LIBINPUT_EVENT_GESTURE_HOLD_END ? GestureKind::Hold
        : type == LIBINPUT_EVENT_GESTURE_PINCH_BEGIN || type == LIBINPUT_EVENT_GESTURE_PINCH_UPDATE
            || type == LIBINPUT_EVENT_GESTURE_PINCH_END ? GestureKind::Pinch : GestureKind::Swipe;
    if (type == LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN || type == LIBINPUT_EVENT_GESTURE_PINCH_BEGIN
        || type == LIBINPUT_EVENT_GESTURE_HOLD_BEGIN) {
        const int fingers = libinput_event_gesture_get_finger_count(data);
        if (!m_gestureDevice && fingers > 0 && fingers <= 32) {
            m_gestureDevice = device;
            m_gesture = {time, kind, GesturePhase::Begin, static_cast<uint32_t>(fingers)};
            activity->pointerGesture(m_gesture);
        }
        return;
    }
    if (device != m_gestureDevice || kind != m_gesture.kind) {
        return;
    }
    if (type == LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE || type == LIBINPUT_EVENT_GESTURE_PINCH_UPDATE) {
        const double x = libinput_event_gesture_get_dx(data);
        const double y = libinput_event_gesture_get_dy(data);
        const double scale = kind == GestureKind::Pinch ? libinput_event_gesture_get_scale(data) : 1;
        const double angle = kind == GestureKind::Pinch ? libinput_event_gesture_get_angle_delta(data) : 0;
        if (representable(x) && representable(y) && representable(scale) && representable(angle) && scale > 0) {
            activity->pointerGesture({time, kind, GesturePhase::Update, m_gesture.fingers,
                                     {static_cast<float>(x), static_cast<float>(y)},
                                     static_cast<float>(scale), static_cast<float>(angle)});
        }
        return;
    }
    m_gestureDevice = nullptr;
    const auto phase = libinput_event_gesture_get_cancelled(data) ? GesturePhase::Cancel : GesturePhase::End;
    activity->pointerGesture({time, kind, phase, m_gesture.fingers});
}

void Input::addTablet(libinput_device *device)
{
    auto *activity = dynamic_cast<SeatActivity *>(&m_events);
    const uint32_t kind = (libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_TABLET_TOOL) ? TabletPenDevice : 0u)
        | (libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_TABLET_PAD) ? TabletPadDevice : 0u);
    if (!activity || !kind || m_tablets.size() >= 64 || m_lastTabletDevice == UINT32_MAX) {
        return;
    }

    TabletDevice info;
    info.id = ++m_lastTabletDevice;
    info.group = info.id;
    info.kind = kind;
    info.vendor = libinput_device_get_id_vendor(device);
    info.product = libinput_device_get_id_product(device);
    info.name = libinput_device_get_name(device);
    info.path = std::string("/dev/input/") + libinput_device_get_sysname(device);
    const auto *group = libinput_device_get_device_group(device);
    for (const auto &[known, tablet] : m_tablets) {
        if (group && libinput_device_get_device_group(known) == group) {
            info.group = tablet.group;
            break;
        }
    }

    if (kind & TabletPadDevice) {
        info.buttons = std::clamp(libinput_device_tablet_pad_get_num_buttons(device), 0, 256);
        const int groups = std::clamp(libinput_device_tablet_pad_get_num_mode_groups(device), 0, 16);
        const int rings = std::clamp(libinput_device_tablet_pad_get_num_rings(device), 0, 32);
        const int strips = std::clamp(libinput_device_tablet_pad_get_num_strips(device), 0, 32);
        const auto appendIndices = [&](auto *mode, int count, auto has) {
            for (int index = 0; index < count; ++index) {
                if (has(mode, index)) {
                    info.padGroups.push_back(index);
                }
            }
        };
        for (int index = 0; index < groups; ++index) {
            auto *mode = libinput_device_tablet_pad_get_mode_group(device, index);
            if (!mode) {
                break;
            }
            const uint32_t modes = std::clamp(libinput_tablet_pad_mode_group_get_num_modes(mode), 1u, 64u);
            info.padGroups.push_back(modes);
            info.padGroups.push_back(std::min(libinput_tablet_pad_mode_group_get_mode(mode), modes - 1));
            const size_t buttonCount = info.padGroups.size();
            info.padGroups.resize(buttonCount + 3);
            const size_t start = info.padGroups.size();
            appendIndices(mode, info.buttons, libinput_tablet_pad_mode_group_has_button);
            info.padGroups[buttonCount] = info.padGroups.size() - start;
            appendIndices(mode, rings, libinput_tablet_pad_mode_group_has_ring);
            info.padGroups[buttonCount + 1] = info.padGroups.size() - start - info.padGroups[buttonCount];
            appendIndices(mode, strips, libinput_tablet_pad_mode_group_has_strip);
            info.padGroups[buttonCount + 2] = info.padGroups.size() - start - info.padGroups[buttonCount] - info.padGroups[buttonCount + 1];
        }
    }
    info.mapping = m_known.at(device).mapping;
    m_tablets.emplace(device, InputTablet{info.id, info.group, {}});
    activity->tabletDevice(info);
}

void Input::removeTablet(libinput_device *device)
{
    if (auto old = m_tablets.extract(device)) {
        if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
            activity->tabletRemoved(old.mapped().id);
        }
    }
}

void Input::tablet(libinput_event *event)
{
    auto *activity = dynamic_cast<SeatActivity *>(&m_events);
    const auto device = m_tablets.find(libinput_event_get_device(event));
    if (!activity || device == m_tablets.end()) {
        return;
    }
    auto &tablet = device->second;
    TabletEvent packet;
    packet.device = tablet.id;
    const auto type = libinput_event_get_type(event);
    if (auto *padEvent = libinput_event_get_tablet_pad_event(event)) {
        auto *group = libinput_event_tablet_pad_get_mode_group(padEvent);
        if (!group) {
            return;
        }
        packet.time = nanos(libinput_event_tablet_pad_get_time_usec(padEvent));
        packet.group = libinput_tablet_pad_mode_group_get_index(group);
        packet.mode = libinput_event_tablet_pad_get_mode(padEvent);
        if (type == LIBINPUT_EVENT_TABLET_PAD_BUTTON) {
            packet.phase = TabletPhase::PadButton;
            packet.code = libinput_event_tablet_pad_get_button_number(padEvent);
            packet.pressed = libinput_event_tablet_pad_get_button_state(padEvent) == LIBINPUT_BUTTON_STATE_PRESSED;
        } else if (type == LIBINPUT_EVENT_TABLET_PAD_RING) {
            packet.phase = TabletPhase::PadRing;
            packet.code = libinput_event_tablet_pad_get_ring_number(padEvent);
            packet.value = libinput_event_tablet_pad_get_ring_position(padEvent);
            packet.pressed = libinput_event_tablet_pad_get_ring_source(padEvent) == LIBINPUT_TABLET_PAD_RING_SOURCE_FINGER;
        } else {
            packet.phase = TabletPhase::PadStrip;
            packet.code = libinput_event_tablet_pad_get_strip_number(padEvent);
            packet.value = libinput_event_tablet_pad_get_strip_position(padEvent);
            packet.pressed = libinput_event_tablet_pad_get_strip_source(padEvent) == LIBINPUT_TABLET_PAD_STRIP_SOURCE_FINGER;
        }
        if (std::isfinite(packet.value)) {
            activity->tabletInput(packet);
        }
        return;
    }

    auto *data = libinput_event_get_tablet_tool_event(event);
    auto *tool = data ? libinput_event_tablet_tool_get_tool(data) : nullptr;
    if (!tool) {
        return;
    }
    const auto toolType = libinput_tablet_tool_get_type(tool);
    if (toolType < LIBINPUT_TABLET_TOOL_TYPE_PEN || toolType > LIBINPUT_TABLET_TOOL_TYPE_LENS) {
        return;
    }
    const uint32_t protocolType = 0x140 + (toolType - LIBINPUT_TABLET_TOOL_TYPE_PEN) + (toolType >= LIBINPUT_TABLET_TOOL_TYPE_MOUSE);
    const uint64_t serial = libinput_tablet_tool_get_serial(tool);
    const uint64_t hardware = libinput_tablet_tool_get_tool_id(tool);
    const auto key = std::tuple{protocolType, serial, hardware};
    auto known = tablet.tools.find(key);
    const uint32_t capabilities = (libinput_tablet_tool_has_pressure(tool) ? TabletPressure : 0u)
        | (libinput_tablet_tool_has_tilt(tool) ? TabletTilt : 0u);

    if (type == LIBINPUT_EVENT_TABLET_TOOL_PROXIMITY) {
        packet.phase = libinput_event_tablet_tool_get_proximity_state(data) == LIBINPUT_TABLET_TOOL_PROXIMITY_STATE_IN
            ? TabletPhase::ProximityIn : TabletPhase::ProximityOut;
        if (packet.phase == TabletPhase::ProximityIn && known == tablet.tools.end() && tablet.tools.size() < 64 && m_lastTabletTool < UINT32_MAX) {
            known = tablet.tools.emplace(key, ++m_lastTabletTool).first;
            activity->tabletTool({known->second, tablet.id, protocolType, serial, hardware, capabilities});
        }
    } else if (type == LIBINPUT_EVENT_TABLET_TOOL_TIP) {
        packet.phase = libinput_event_tablet_tool_get_tip_state(data) == LIBINPUT_TABLET_TOOL_TIP_DOWN ? TabletPhase::Down : TabletPhase::Up;
    } else if (type == LIBINPUT_EVENT_TABLET_TOOL_BUTTON) {
        packet.phase = TabletPhase::Button;
        packet.code = libinput_event_tablet_tool_get_button(data);
        if (packet.code == KEY_RESERVED || packet.code > KEY_MAX) {
            return;
        }
        packet.pressed = libinput_event_tablet_tool_get_button_state(data) == LIBINPUT_BUTTON_STATE_PRESSED;
    }
    if (known == tablet.tools.end()) {
        return;
    }

    if (type != LIBINPUT_EVENT_TABLET_TOOL_BUTTON) {
        readTool(device->first, tool);
    }
    packet.tool = known->second;
    packet.time = nanos(libinput_event_tablet_tool_get_time_usec(data));
    if (packet.phase != TabletPhase::ProximityOut) {
        const double x = libinput_event_tablet_tool_get_x_transformed(data, 1);
        const double y = libinput_event_tablet_tool_get_y_transformed(data, 1);
        const double pressure = capabilities & TabletPressure ? libinput_event_tablet_tool_get_pressure(data) : 0;
        const double tiltX = capabilities & TabletTilt ? libinput_event_tablet_tool_get_tilt_x(data) : 0;
        const double tiltY = capabilities & TabletTilt ? libinput_event_tablet_tool_get_tilt_y(data) : 0;
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(pressure) || !std::isfinite(tiltX) || !std::isfinite(tiltY)) {
            return;
        }
        packet.point = {static_cast<float>(std::clamp(x, 0.0, 1.0)), static_cast<float>(std::clamp(y, 0.0, 1.0))};
        packet.pressure = capabilities & TabletPressure ? m_known.at(device->first).curve.at(pressure) : 0;
        packet.tiltX = std::clamp(tiltX, -90.0, 90.0);
        packet.tiltY = std::clamp(tiltY, -90.0, 90.0);
    }
    activity->tabletInput(packet);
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
        configureDevice(device);
        publishDevice(device);
        addTablet(device);
        break;
    case LIBINPUT_EVENT_DEVICE_REMOVED:
        removeTablet(device);
        if (m_gestureDevice == device) {
            cancelGesture(monotonicNow());
        }
        m_lids.erase(device);
        if (auto *observer = dynamic_cast<InputDeviceObserver *>(&m_events)) {
            observer->deviceRemoved(libinput_device_get_sysname(device));
        }
        m_known.erase(device);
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
            const double rawX = libinput_event_pointer_get_dx_unaccelerated(pointer);
            const double rawY = libinput_event_pointer_get_dy_unaccelerated(pointer);
            if (representable(dx) && representable(dy) && representable(rawX) && representable(rawY)) {
                if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
                    activity->relativePointer(time, dx, dy, rawX, rawY);
                } else {
                    m_events.pointerMoved(time, dx, dy);
                }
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
            const auto known = m_known.find(device);
            const double factor = known == m_known.end() ? 1 : known->second.scrollFactor;
            for (const auto axis : {LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL}) {
                if (!libinput_event_pointer_has_axis(pointer, axis)) {
                    continue;
                }
                const double value = libinput_event_pointer_get_scroll_value(pointer, axis) * factor;
                const double v120 = source == AxisSource::Wheel
                    ? libinput_event_pointer_get_scroll_value_v120(pointer, axis) * factor : 0;
                if (!representable(value)) {
                    continue;
                }
                const bool horizontal = axis == LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL;
                const int32_t steps = wheelSteps(v120, source);
                auto *activity = dynamic_cast<SeatActivity *>(&m_events);
                if (activity && libinput_device_config_scroll_get_natural_scroll_enabled(device)) {
                    activity->invertedPointerAxis(time, horizontal, value, steps, static_cast<uint32_t>(source));
                } else {
                    m_events.pointerAxis(time, horizontal, value, steps, source);
                }
            }
        }
        break;
    }
    case LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN:
    case LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE:
    case LIBINPUT_EVENT_GESTURE_SWIPE_END:
    case LIBINPUT_EVENT_GESTURE_PINCH_BEGIN:
    case LIBINPUT_EVENT_GESTURE_PINCH_UPDATE:
    case LIBINPUT_EVENT_GESTURE_PINCH_END:
    case LIBINPUT_EVENT_GESTURE_HOLD_BEGIN:
    case LIBINPUT_EVENT_GESTURE_HOLD_END:
        gesture(event);
        break;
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
            double wide = 0;
            double high = 0;
            libinput_device_get_size(device, &wide, &high);
            if (auto *activity = dynamic_cast<SeatActivity *>(&m_events)) {
                const auto known = m_known.find(device);
                activity->touchPanel({static_cast<float>(wide), static_cast<float>(high)}, known == m_known.end() ? std::string() : known->second.mapping.output);
            }
            m_events.touchDown(time, slot, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
        } else if (type == LIBINPUT_EVENT_TOUCH_MOTION && m_touches.contains(slot)) {
            m_events.touchMoved(time, slot, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
        }
        break;
    }
    case LIBINPUT_EVENT_SWITCH_TOGGLE: {
        auto *toggle = libinput_event_get_switch_event(event);
        const bool on = libinput_event_switch_get_switch_state(toggle) == LIBINPUT_SWITCH_STATE_ON;
        auto *activity = dynamic_cast<SeatActivity *>(&m_events);
        if (!activity) {
            break;
        }
        if (libinput_event_switch_get_switch(toggle) == LIBINPUT_SWITCH_TABLET_MODE) {
            activity->folded(on);
        } else if (libinput_event_switch_get_switch(toggle) == LIBINPUT_SWITCH_LID && !on) {
            activity->lidOpened();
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
        tablet(event);
        break;
    case LIBINPUT_EVENT_TABLET_PAD_DIAL:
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
