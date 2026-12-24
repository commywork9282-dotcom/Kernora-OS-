// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "seat.h"
#include "tablets.h"
#include "input_method.h"
#include "inhibit.h"
#include "x11/manager.h"

#include "bridge.h"
#include "shell.h"
#include "surface.h"

#include <algorithm>
#include <cstring>

namespace bridge
{
namespace
{
constexpr uint32_t wheel = 1;
constexpr uint32_t finger = 2;
constexpr int32_t fullStep = 120;
constexpr int32_t farthestHot = 1024;

uint32_t milliseconds(uint64_t nanoseconds)
{
    return static_cast<uint32_t>(nanoseconds / 1000000);
}

wl_fixed_t fixed(double value)
{
    return wl_fixed_from_double(value);
}

const struct wl_pointer_interface pointerCalls = {
    .set_cursor =
        [](wl_client *, wl_resource *pointer, uint32_t serial, wl_resource *surface, int32_t x, int32_t y) {
            if (Seat *seat = from<Seat>(pointer)) {
                seat->setCursor(pointer, serial, surface, x, y);
            }
        },
    .release = letGo,
};
const struct wl_keyboard_interface keyboardCalls = {
    .release = letGo,
};
const struct wl_touch_interface touchCalls = {
    .release = letGo,
};

void left(wl_resource *resource)
{
    if (Seat *seat = from<Seat>(resource)) {
        seat->forget(resource);
    }
}
}

void Seat::announce(wl_display *display)
{
    static const struct wl_seat_interface calls = {
        .get_pointer = [](wl_client *, wl_resource *seat, uint32_t id) { from<Seat>(seat)->getPointer(seat, id); },
        .get_keyboard = [](wl_client *, wl_resource *seat, uint32_t id) { from<Seat>(seat)->getKeyboard(seat, id); },
        .get_touch = [](wl_client *, wl_resource *seat, uint32_t id) { from<Seat>(seat)->getTouch(seat, id); },
        .release = letGo,
    };
    wl_global_create(display, &wl_seat_interface, 9, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        Seat &seat = Client::of(client).seat();
        if (wl_resource *resource = makePlain(client, wl_seat_interface, &calls, static_cast<int>(version), id, &seat, left)) {
            seat.add(resource);
        }
    });
}

Seat::Seat(Client &client)
    : m_client(client)
    , m_id(client.display().allocate_id(kdp::ObjectType::seat))
    , m_clipboard(client, *this, Selection::Kind::Clipboard)
    , m_primary(client, *this, Selection::Kind::Primary)
    , m_drag(client)
{
    kdp::connection::get_seat(client.channel(), Client::home, m_id);
    client.display().listen(m_id, static_cast<kdp::SeatEvents *>(this));
}

Seat::~Seat() = default;

void Seat::add(wl_resource *resource)
{
    m_seats.push_back(resource);
    if (wl_resource_get_version(resource) >= WL_SEAT_NAME_SINCE_VERSION) {
        wl_seat_send_name(resource, "seat0");
    }
    wl_seat_send_capabilities(resource, m_capabilities);
}

void Seat::getPointer(wl_resource *seat, uint32_t id)
{
    wl_resource *resource = makePlain(m_client.wayland(), wl_pointer_interface, &pointerCalls, wl_resource_get_version(seat), id, this, left);
    if (resource) {
        m_pointers.push_back(resource);
        enter(resource);
    }
}

void Seat::getKeyboard(wl_resource *seat, uint32_t id)
{
    wl_resource *resource = makePlain(m_client.wayland(), wl_keyboard_interface, &keyboardCalls, wl_resource_get_version(seat), id, this, left);
    if (resource) {
        m_keyboards.push_back(resource);
        sendRepeat(resource);
        sendKeymap(resource);
        enterKeyboard(resource);
    }
}

void Seat::getTouch(wl_resource *seat, uint32_t id)
{
    wl_resource *resource = makePlain(m_client.wayland(), wl_touch_interface, &touchCalls, wl_resource_get_version(seat), id, this, left);
    if (resource) {
        m_touches.push_back(resource);
    }
}

void Seat::forget(wl_resource *resource)
{
    if (std::find(m_pointers.begin(), m_pointers.end(), resource) != m_pointers.end()) {
        cancelGestures(wl_display_next_serial(wl_client_get_display(m_client.wayland())), resource);
    }
    for (std::vector<wl_resource *> *resources : {&m_seats, &m_pointers, &m_keyboards, &m_touches}) {
        std::erase(*resources, resource);
    }
}

void Seat::setCursor(wl_resource *pointer, uint32_t serial, wl_resource *target, int32_t x, int32_t y)
{
    Surface *surface = from<Surface>(target);
    if (surface && (surface->role() || !surface->take(RoleKind::Cursor))) {
        wl_resource_post_error(pointer, WL_POINTER_ERROR_ROLE, "the surface has another role");
        return;
    }
    m_cursor = surface ? surface->link() : Link<Surface>();
    if (surface) {
        surface->followPointer();
    }
    m_cursorSerial = serial;
    m_hotX = std::clamp(x, -farthestHot, farthestHot);
    m_hotY = std::clamp(y, -farthestHot, farthestHot);
    m_client.commit({}, false);
    sendCursor(surface);
}

const Surface *Seat::under() const
{
    return m_under ? m_under->surface.get() : nullptr;
}

void Seat::sendCursor(const Surface *surface)
{
    const float scale = m_client.bridge().xscale(m_client.wayland());
    kdp::seat::set_cursor(m_client.channel(), m_id, m_cursorSerial, surface ? surface->node() : 0, static_cast<float>(m_hotX) / scale, static_cast<float>(m_hotY) / scale);
}

void Seat::setCursorShape(uint32_t serial, uint32_t shape)
{
    if (m_lastEnter == serial && (m_drag.sourcing() || (m_under && m_under->surface))) {
        m_cursor = {};
        kdp::seat::set_cursor_shape(m_client.channel(), m_id, serial, shape);
    }
}

void Seat::shiftCursor(Surface &surface, int32_t x, int32_t y)
{
    if (m_cursor.get() == &surface) {
        m_hotX = std::clamp(m_hotX - std::clamp(x, -farthestHot, farthestHot), -farthestHot, farthestHot);
        m_hotY = std::clamp(m_hotY - std::clamp(y, -farthestHot, farthestHot), -farthestHot, farthestHot);
        sendCursor(&surface);
    }
    if (m_tablets) {
        m_tablets->shiftCursor(surface, x, y);
    }
}

uint32_t Seat::id() const
{
    return m_id;
}

bool Seat::focused() const
{
    return m_focus.has_value();
}

bool Seat::focused(const Surface &surface) const
{
    return m_focus && m_focus->surface.get() == &surface;
}

void Seat::surfaceGone(const Surface &surface)
{
    if (m_under && m_under->surface.get() == &surface) {
        finishFrames();
        cancelGestures(m_under->serial);
        for (wl_resource *pointer : m_pointers) {
            wl_pointer_send_leave(pointer, m_under->serial, surface.resource());
        }
        framePointer();
    }
    if (focused(surface)) {
        for (wl_resource *keyboard : m_keyboards) {
            wl_keyboard_send_leave(keyboard, m_focus->serial, surface.resource());
        }
    }
}

void Seat::surfaceBack(uint32_t window)
{
    if (m_focus && !m_focus->surface && window && m_focus->window == window) {
        m_focus->surface = byWindow(window);
        for (wl_resource *keyboard : m_keyboards) {
            enterKeyboard(keyboard);
        }
    }
}

void Seat::overheardKey(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed)
{
    if (focused() || (pressed ? !m_overheard.insert(key).second : !m_overheard.erase(key))) {
        return;
    }
    m_overheardTime = milliseconds(time);
    for (wl_resource *keyboard : m_keyboards) {
        wl_keyboard_send_key(keyboard, serial, m_overheardTime, key, pressed);
    }
}

void Seat::overheardModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    const bool same = m_modifiers.depressed == depressed && m_modifiers.latched == latched && m_modifiers.locked == locked && m_modifiers.group == group;
    if (focused() || same) {
        return;
    }
    m_modifiers = {serial, depressed, latched, locked, group};
    for (wl_resource *keyboard : m_keyboards) {
        wl_keyboard_send_modifiers(keyboard, serial, depressed, latched, locked, group);
    }
}

void Seat::overheardButton(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed)
{
    if (m_under) {
        return;
    }
    finishFrames();
    for (wl_resource *pointer : m_pointers) {
        wl_pointer_send_button(pointer, serial, milliseconds(time), button, pressed);
    }
    framePointer();
}

void Seat::watchSelection()
{
    if (!std::exchange(m_watchingSelection, true)) {
        m_clipboard.awaitSnapshot();
        m_primary.awaitSnapshot();
        kdp::seat::watch_selection(m_client.channel(), m_id, 1);
    }
}

Selection &Seat::selection(Selection::Kind kind)
{
    return kind == Selection::Kind::Clipboard ? m_clipboard : m_primary;
}

Link<Surface> Seat::byPicture(uint32_t layer) const
{
    for (Surface *surface : m_client.surfaces) {
        if (surface->picture() == layer) {
            return surface->link();
        }
    }
    return {};
}

Link<Surface> Seat::byWindow(uint32_t window) const
{
    for (Surface *surface : m_client.surfaces) {
        const Role *role = surface->role();
        if (role && role->window() == window) {
            return surface->link();
        }
    }
    return {};
}

void Seat::enter(wl_resource *pointer) const
{
    if (m_under && m_under->surface) {
        const float scale = m_client.bridge().xscale(m_client.wayland());
        wl_pointer_send_enter(pointer, m_under->serial, m_under->surface->resource(), fixed(m_under->x * scale), fixed(m_under->y * scale));
        if (wl_resource_get_version(pointer) >= WL_POINTER_FRAME_SINCE_VERSION) {
            wl_pointer_send_frame(pointer);
        }
    }
}

void Seat::enterKeyboard(wl_resource *keyboard) const
{
    if (!m_focus || !m_focus->surface) {
        return;
    }
    wl_array keys;
    wl_array_init(&keys);
    const size_t bytes = m_focus->keys.size() * sizeof(uint32_t);
    if (void *place = bytes ? wl_array_add(&keys, bytes) : nullptr) {
        std::memcpy(place, m_focus->keys.data(), bytes);
    }
    wl_keyboard_send_enter(keyboard, m_focus->serial, m_focus->surface->resource(), &keys);
    wl_array_release(&keys);
    wl_keyboard_send_modifiers(keyboard, m_modifiers.serial ? m_modifiers.serial : m_focus->serial, m_modifiers.depressed, m_modifiers.latched, m_modifiers.locked,
                               m_modifiers.group);
}

void Seat::sendKeymap(wl_resource *keyboard) const
{
    if (m_keymap) {
        wl_keyboard_send_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, m_keymap.get(), m_keymapSize);
    }
}

void Seat::sendRepeat(wl_resource *keyboard) const
{
    if (wl_resource_get_version(keyboard) >= WL_KEYBOARD_REPEAT_INFO_SINCE_VERSION) {
        const uint32_t rate = m_interval ? std::max(1u, (1000000 + m_interval / 2) / m_interval) : 0;
        wl_keyboard_send_repeat_info(keyboard, static_cast<int32_t>(rate), static_cast<int32_t>(m_delay / 1000));
    }
}

void Seat::framePointer()
{
    m_axisTime.reset();
    m_axes = 0;
    for (wl_resource *pointer : m_pointers) {
        if (wl_resource_get_version(pointer) >= WL_POINTER_FRAME_SINCE_VERSION) {
            wl_pointer_send_frame(pointer);
        }
    }
}

void Seat::frameTouch()
{
    m_touchTime.reset();
    for (wl_resource *touch : m_touches) {
        wl_touch_send_frame(touch);
    }
}

void Seat::finishFrames()
{
    if (m_axisTime) {
        framePointer();
    }
    if (m_touchTime) {
        frameTouch();
    }
}

void Seat::capabilities(uint32_t mask)
{
    m_capabilities = mask;
    for (wl_resource *seat : m_seats) {
        wl_seat_send_capabilities(seat, mask);
    }
}

void Seat::keymap(uint32_t, kdp::UniqueFd memory, uint32_t size)
{
    m_keymap = std::move(memory);
    m_keymapSize = size;
    m_client.bridge().inputMethod().keymap(*this);
    for (wl_resource *keyboard : m_keyboards) {
        sendKeymap(keyboard);
    }
}

void Seat::repeat(uint32_t delay, uint32_t interval)
{
    m_delay = delay;
    m_interval = interval;
    for (wl_resource *keyboard : m_keyboards) {
        sendRepeat(keyboard);
    }
}

void Seat::pointer_enter(uint32_t serial, uint32_t layer, float x, float y)
{
    finishFrames();
    m_lastEnter = serial;
    m_under = Under{byPicture(layer), serial, x, y};
    if (m_cursor && m_under->surface) {
        m_cursor->followPointer();
    }
    for (wl_resource *pointer : m_pointers) {
        enter(pointer);
    }
}

void Seat::pointer_leave(uint32_t serial, uint32_t)
{
    finishFrames();
    cancelGestures(serial);
    const std::optional<Under> last = std::exchange(m_under, std::nullopt);
    if (last && last->surface) {
        for (wl_resource *pointer : m_pointers) {
            wl_pointer_send_leave(pointer, serial, last->surface->resource());
        }
        framePointer();
    }
}

void Seat::pointer_motion(uint64_t time, float x, float y)
{
    finishFrames();
    if (!m_under || !m_under->surface) {
        return;
    }
    m_under->x = x;
    m_under->y = y;
    const float scale = m_client.bridge().xscale(m_client.wayland());
    for (wl_resource *pointer : m_pointers) {
        wl_pointer_send_motion(pointer, milliseconds(time), fixed(x * scale), fixed(y * scale));
    }
    framePointer();
}

void Seat::pointer_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->button(serial, pressed != 0);
    }
    finishFrames();
    if (!m_under || !m_under->surface) {
        return;
    }
    for (wl_resource *pointer : m_pointers) {
        wl_pointer_send_button(pointer, serial, milliseconds(time), button, pressed ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
    }
    framePointer();
}

void Seat::pointer_axis(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source)
{
    scroll(time, axis, value, steps, source, false);
}

void Seat::pointer_axis_inverted(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source)
{
    scroll(time, axis, value, steps, source, true);
}

void Seat::scroll(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source, bool inverted)
{
    if (axis > 1 || (value == 0 && steps == 0 && source != finger)) {
        return;
    }
    const uint32_t bit = 1u << axis;
    if (m_axisTime != time || m_axisSource != source || m_axes & bit) {
        finishFrames();
    }
    if (!m_under || !m_under->surface) {
        return;
    }
    const bool first = !m_axisTime;
    m_axisTime = time;
    m_axisSource = source;
    m_axes |= bit;
    constexpr double limit = INT32_MAX / 256.0;
    const wl_fixed_t delta = fixed(std::clamp<double>(value, -limit, limit));
    const uint32_t which = axis ? WL_POINTER_AXIS_HORIZONTAL_SCROLL : WL_POINTER_AXIS_VERTICAL_SCROLL;
    for (wl_resource *pointer : m_pointers) {
        const int version = wl_resource_get_version(pointer);
        if (first && version >= WL_POINTER_AXIS_SOURCE_SINCE_VERSION) {
            wl_pointer_send_axis_source(pointer,
                                        source == wheel        ? WL_POINTER_AXIS_SOURCE_WHEEL
                                            : source == finger ? WL_POINTER_AXIS_SOURCE_FINGER
                                                               : WL_POINTER_AXIS_SOURCE_CONTINUOUS);
        }
        if (steps && version >= WL_POINTER_AXIS_VALUE120_SINCE_VERSION) {
            wl_pointer_send_axis_value120(pointer, which, steps);
        } else if (steps / fullStep && version >= WL_POINTER_AXIS_DISCRETE_SINCE_VERSION) {
            wl_pointer_send_axis_discrete(pointer, which, steps / fullStep);
        }
        if (value != 0 || steps != 0) {
            if (version >= WL_POINTER_AXIS_RELATIVE_DIRECTION_SINCE_VERSION) {
                wl_pointer_send_axis_relative_direction(pointer, which, inverted ? WL_POINTER_AXIS_RELATIVE_DIRECTION_INVERTED
                                                                                : WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
            }
            const wl_fixed_t amount = delta != 0 ? delta : (value < 0 || (value == 0 && steps < 0)) ? -1 : 1;
            wl_pointer_send_axis(pointer, milliseconds(time), which, amount);
        } else if (version >= WL_POINTER_AXIS_STOP_SINCE_VERSION) {
            wl_pointer_send_axis_stop(pointer, milliseconds(time), which);
        }
    }
}

void Seat::keyboard_enter(uint32_t serial, uint32_t window, std::span<const std::byte> keys)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->keyboard(window);
    }
    for (const uint32_t key : std::exchange(m_overheard, {})) {
        for (wl_resource *keyboard : m_keyboards) {
            wl_keyboard_send_key(keyboard, serial, m_overheardTime, key, WL_KEYBOARD_KEY_STATE_RELEASED);
        }
    }
    m_focus = Focus{byWindow(window), serial, std::vector<uint32_t>(keys.size() / sizeof(uint32_t)), window};
    if (!m_focus->keys.empty()) {
        std::memcpy(m_focus->keys.data(), keys.data(), m_focus->keys.size() * sizeof(uint32_t));
    }
    if (m_focus->surface && m_focus->surface->shortcutInhibitor) {
        shortcutInhibitActive(m_focus->surface->shortcutInhibitor);
    }
    m_modifiers.serial = serial;
    m_clipboard.show();
    m_primary.show();
    for (wl_resource *keyboard : m_keyboards) {
        enterKeyboard(keyboard);
    }
    m_client.bridge().inputMethod().enter(*this, serial, m_focus->surface, m_protectedKeyboard);
}

void Seat::keyboard_leave(uint32_t serial, uint32_t)
{
    m_client.bridge().inputMethod().leave(*this, serial);
    m_skipReleases.clear();
    const std::optional<Focus> last = std::exchange(m_focus, std::nullopt);
    if (last && last->surface) {
        for (wl_resource *keyboard : m_keyboards) {
            wl_keyboard_send_leave(keyboard, serial, last->surface->resource());
        }
    }
}

void Seat::key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed)
{
    if (!m_focus) {
        return;
    }
    std::erase(m_focus->keys, key);
    if (pressed) {
        m_focus->keys.push_back(key);
    }
    if (m_skipReleases.erase(key) && !pressed) {
        return;
    }
    if (!m_client.bridge().inputMethod().key(*this, serial, milliseconds(time), key, pressed)) {
        sendKey(serial, milliseconds(time), key, pressed);
    }
}

void Seat::sendKey(uint32_t serial, uint32_t time, uint32_t key, uint32_t pressed)
{
    if (m_focus && m_focus->surface) {
        for (wl_resource *keyboard : m_keyboards) {
            wl_keyboard_send_key(keyboard, serial, time, key, pressed);
        }
    }
}

void Seat::modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    m_client.bridge().keyStates().modifiers(depressed, latched, locked);
    m_modifiers = {serial, depressed, latched, locked, group};
    if (!m_client.bridge().inputMethod().modifiers(*this, serial, depressed, latched, locked, group)) {
        sendModifiers(serial, depressed, latched, locked, group);
    }
}

void Seat::sendModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    if (m_focus && m_focus->surface) {
        for (wl_resource *keyboard : m_keyboards) {
            wl_keyboard_send_modifiers(keyboard, serial, depressed, latched, locked, group);
        }
    }
}

void Seat::touch_down(uint32_t serial, uint64_t time, uint32_t layer, int32_t id, float x, float y)
{
    if (m_touchTime && m_touchTime != time) {
        finishFrames();
    }
    const Link<Surface> surface = byPicture(layer);
    if (!surface) {
        return;
    }
    m_touchTime = time;
    m_fingers.insert_or_assign(id, surface);
    const float scale = m_client.bridge().xscale(m_client.wayland());
    for (wl_resource *touch : m_touches) {
        wl_touch_send_down(touch, serial, milliseconds(time), surface->resource(), id, fixed(x * scale), fixed(y * scale));
    }
}

void Seat::touch_motion(uint64_t time, int32_t id, float x, float y)
{
    if (m_touchTime && m_touchTime != time) {
        finishFrames();
    }
    const auto at = m_fingers.find(id);
    if (at == m_fingers.end() || !at->second) {
        return;
    }
    m_touchTime = time;
    const float scale = m_client.bridge().xscale(m_client.wayland());
    for (wl_resource *touch : m_touches) {
        wl_touch_send_motion(touch, milliseconds(time), id, fixed(x * scale), fixed(y * scale));
    }
}

void Seat::touch_up(uint32_t serial, uint64_t time, int32_t id)
{
    if (m_touchTime && m_touchTime != time) {
        finishFrames();
    }
    const auto known = m_fingers.extract(id);
    if (!known || !known.mapped()) {
        return;
    }
    m_touchTime = time;
    for (wl_resource *touch : m_touches) {
        wl_touch_send_up(touch, serial, milliseconds(time), id);
    }
}

void Seat::touch_cancel()
{
    m_touchTime.reset();
    if (!m_fingers.empty()) {
        m_fingers.clear();
        for (wl_resource *touch : m_touches) {
            wl_touch_send_cancel(touch);
        }
    }
}

void Seat::selection(uint32_t kind, uint32_t number, std::string_view types)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->selection(kind, number, types);
    }
    selection(kind == static_cast<uint32_t>(Selection::Kind::Clipboard) ? Selection::Kind::Clipboard : Selection::Kind::Primary).set(number, types);
}
}
