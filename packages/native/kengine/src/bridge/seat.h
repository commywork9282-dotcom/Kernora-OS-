// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"
#include "drag.h"
#include "selection.h"

#include <map>
#include <optional>
#include <set>
#include <vector>

namespace bridge
{
class PointerConstraint;
class Tablets;

class Seat final : private kdp::SeatEvents
{
public:
    static void announce(wl_display *display);
    explicit Seat(Client &client);
    ~Seat() override;

    void add(wl_resource *resource);
    void getPointer(wl_resource *seat, uint32_t id);
    void getKeyboard(wl_resource *seat, uint32_t id);
    void getTouch(wl_resource *seat, uint32_t id);
    void forget(wl_resource *resource);
    void setCursor(wl_resource *pointer, uint32_t serial, wl_resource *surface, int32_t x, int32_t y);
    void setCursorShape(uint32_t serial, uint32_t shape);
    void shiftCursor(Surface &surface, int32_t x, int32_t y);
    void finishFrames();
    uint32_t nextConstraint();
    void addConstraint(uint32_t number, PointerConstraint &constraint);
    void forgetConstraint(uint32_t number);
    bool canAddRelative() const;
    void addRelative(wl_resource *resource);
    void forgetRelative(wl_resource *resource);
    uint32_t id() const;
    bool focused() const;
    bool focused(const Surface &surface) const;
    void surfaceGone(const Surface &surface);
    void surfaceBack(uint32_t window);
    void overheardKey(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed);
    void overheardModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);
    void overheardButton(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed);
    Drag &drag() { return m_drag; }
    const Surface *under() const;
    void watchSelection();
    Selection &selection(Selection::Kind kind);
    static void announceGestures(wl_display *display);
    Tablets &tablets();
    void addGesture(wl_resource *manager, wl_resource *pointer, uint32_t id, uint32_t kind);

private:
    friend class Tablets;
    friend class InputMethod;
    struct Under {
        Link<Surface> surface;
        uint32_t serial = 0;
        double x = 0;
        double y = 0;
    };
    struct Focus {
        Link<Surface> surface;
        uint32_t serial = 0;
        std::vector<uint32_t> keys;
        uint32_t window = 0;
    };
    struct Modifiers {
        uint32_t serial = 0;
        uint32_t depressed = 0;
        uint32_t latched = 0;
        uint32_t locked = 0;
        uint32_t group = 0;
    };
    Link<Surface> byPicture(uint32_t layer) const;
    Link<Surface> byWindow(uint32_t window) const;
    void enter(wl_resource *pointer) const;
    void enterKeyboard(wl_resource *keyboard) const;
    void sendCursor(const Surface *surface);
    void sendKeymap(wl_resource *keyboard) const;
    void sendRepeat(wl_resource *keyboard) const;
    void framePointer();
    void frameTouch();

    void capabilities(uint32_t mask) override;
    void keymap(uint32_t format, kdp::UniqueFd memory, uint32_t size) override;
    void repeat(uint32_t delay, uint32_t interval) override;
    void pointer_enter(uint32_t serial, uint32_t layer, float x, float y) override;
    void pointer_leave(uint32_t serial, uint32_t layer) override;
    void layouts(uint32_t, std::string_view) override {}
    void pointer_axis_inverted(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source) override;
    void scroll(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source, bool inverted);
    void relative_motion(uint64_t microseconds, float dx, float dy, float rawX, float rawY) override;
    void pointer_constraint(uint32_t number, uint32_t active) override;
    void pointer_motion(uint64_t time, float x, float y) override;
    void pointer_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed) override;
    void pointer_axis(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source) override;
    void keyboard_enter(uint32_t serial, uint32_t window, std::span<const std::byte> keys) override;
    void keyboard_leave(uint32_t serial, uint32_t window) override;
    void key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed) override;
    void modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) override;
    void touch_down(uint32_t serial, uint64_t time, uint32_t layer, int32_t id, float x, float y) override;
    void touch_motion(uint64_t time, int32_t id, float x, float y) override;
    void touch_up(uint32_t serial, uint64_t time, int32_t id) override;
    void touch_cancel() override;
    void selection(uint32_t kind, uint32_t number, std::string_view types) override;

    Client &m_client;
    uint32_t m_id;
    std::vector<wl_resource *> m_seats;
    std::vector<wl_resource *> m_pointers;
    std::vector<wl_resource *> m_relativePointers;
    std::map<uint32_t, PointerConstraint *> m_constraints;
    uint32_t m_lastConstraint = 0;
    std::vector<wl_resource *> m_keyboards;
    std::vector<wl_resource *> m_touches;
    uint32_t m_capabilities = 0;
    kdp::UniqueFd m_keymap;
    uint32_t m_keymapSize = 0;
    uint32_t m_delay = 0;
    uint32_t m_interval = 0;
    std::optional<Under> m_under;
    std::optional<Focus> m_focus;
    Modifiers m_modifiers;
    std::map<int32_t, Link<Surface>> m_fingers;
    std::optional<uint64_t> m_axisTime;
    uint32_t m_axes = 0;
    std::optional<uint64_t> m_touchTime;
    Link<Surface> m_cursor;
    uint32_t m_cursorSerial = 0;
    int32_t m_hotX = 0;
    int32_t m_hotY = 0;
    bool m_watchingSelection = false;
    Selection m_clipboard;
    Selection m_primary;
    Drag m_drag;
    uint32_t m_lastEnter = 0;
    uint32_t m_axisSource = 0;

    struct GestureResource {
        wl_resource *pointer;
        uint32_t kind;
        bool active = false;
    };
    std::map<wl_resource *, GestureResource> m_gestures;
    uint32_t m_gestureTime = 0;
    void pointer_gesture(uint32_t serial, uint64_t time, uint32_t layer, uint32_t kind, uint32_t phase,
                         uint32_t fingers, float dx, float dy, float scale, float angle) override;
    void cancelGestures(uint32_t serial, wl_resource *pointer = nullptr);
    void workspace_swipe(uint32_t, uint32_t, uint32_t, float) override {}
    void tablet_device(uint32_t id, uint32_t group, uint32_t kind, uint32_t vendor, uint32_t product, uint32_t buttons,
                       std::string_view name, std::string_view path, std::span<const std::byte> groups) override;
    void tablet_removed(uint32_t id) override;
    void tablet_tool(uint32_t id, uint32_t device, uint32_t type, uint64_t serial, uint64_t hardware, uint32_t capabilities) override;
    void tablet_input(uint32_t serial, uint64_t time, uint32_t layer, uint32_t device, uint32_t tool, uint32_t phase,
                      float x, float y, float pressure, float tiltX, float tiltY, uint32_t code, uint32_t pressed,
                      uint32_t group, uint32_t mode, float value) override;
    std::unique_ptr<Tablets> m_tablets;
    bool m_protectedKeyboard = false;
    std::set<uint32_t> m_skipReleases;
    std::set<uint32_t> m_overheard;
    uint32_t m_overheardTime = 0;
    void virtual_keyboard_state(uint32_t) override {}
    void keyboard_protected(uint32_t on) override { m_protectedKeyboard = on != 0; }
    void sendKey(uint32_t serial, uint32_t time, uint32_t key, uint32_t pressed);
    void sendModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);
};
}
