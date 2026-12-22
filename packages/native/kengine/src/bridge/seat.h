// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"
#include "drag.h"
#include "selection.h"

#include <map>
#include <optional>
#include <vector>

namespace bridge
{
class PointerConstraint;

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
    Drag &drag() { return m_drag; }
    void watchSelection();
    Selection &selection(Selection::Kind kind);

private:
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
};
}
