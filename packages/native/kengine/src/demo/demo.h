/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "client.h"

#include <array>
#include <chrono>
#include <optional>
#include <string>

namespace demo {

using Clock = std::chrono::steady_clock;

class Demo final : private kdp::ConnectionEvents,
                   private kdp::BufferEvents,
                   private kdp::TransactionEvents,
                   private kdp::WindowEvents,
                   private kdp::SeatEvents {
public:
    explicit Demo(kdp::Display &display);
    ~Demo() override;
    bool start();
    int run(std::optional<Clock::time_point> end);

private:
    struct Place {
        float x = 0;
        float y = 0;
    };
    struct Picture {
        uint32_t buffer = 0;
        uint32_t width = 0;
        uint32_t height = 0;
    };
    void spring(uint32_t layer, uint32_t property, float target, float stiffness, float damping, uint32_t delay = 0);
    void curve(uint32_t layer, uint32_t property, float target);
    void commit();
    void fill();
    Place corner() const;
    void place();
    void move_on();
    void press(bool inside);
    void lift(bool inside);
    void press_background(uint32_t serial);
    void leave();
    void tick();
    void busy();

    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override;
    void done(uint32_t serial) override;
    void error(uint32_t object, uint32_t code, std::string_view message) override;
    void deleted(uint32_t id) override;
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank) override;
    void output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh) override;
    void output_gone(uint32_t name) override;
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t) override {}
    void monitor_code(uint32_t, std::string_view) override {}
    void output_turn(uint32_t, uint32_t) override {}
    void overheard_key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void overheard_modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void overheard_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count) override;
    void released() override;
    void failed() override;
    void presented(uint32_t serial, uint64_t time, uint32_t refresh) override;
    void finished(uint32_t layer, uint32_t property, float value) override;
    void drawn(uint32_t, uint64_t) override {}
    void unused(uint32_t) override {}
    void configure(uint32_t serial, float width, float height, uint32_t states, float scale) override;
    void close() override;
    void kill() override {}
    void placed(float x, float y) override;
    void bounds(float width, float height) override;
    void place(float, float) override {}
    void borders(float, float, float, float) override {}
    void number(uint32_t) override {}
    void screens(uint32_t, uint32_t, std::span<const std::byte>) override {}
    void capabilities(uint32_t mask) override;
    void keymap(uint32_t format, kdp::UniqueFd memory, uint32_t size) override;
    void repeat(uint32_t delay, uint32_t interval) override;
    void pointer_enter(uint32_t serial, uint32_t layer, float x, float y) override;
    void pointer_leave(uint32_t serial, uint32_t layer) override;
    void pointer_axis_inverted(uint64_t, uint32_t, float, int32_t, uint32_t) override {}
    void pointer_gesture(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float) override {}
    void tablet_device(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string_view, std::string_view, std::span<const std::byte>) override {}
    void tablet_removed(uint32_t) override {}
    void virtual_keyboard_state(uint32_t) override {}
    void keyboard_protected(uint32_t) override {}
    void tablet_tool(uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t) override {}
    void tablet_input(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float, float, uint32_t,
                      uint32_t, uint32_t, uint32_t, float) override {}
    void workspace_swipe(uint32_t, uint32_t, uint32_t, float) override {}
    void layouts(uint32_t, std::string_view) override {}
    void relative_motion(uint64_t, float, float, float, float) override {}
    void pointer_constraint(uint32_t, uint32_t) override {}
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

    kdp::Display &display_;
    kdp::Channel &channel_;
    uint32_t window_ = 0;
    uint32_t root_ = 0;
    uint32_t card_ = 0;
    std::array<uint32_t, 3> dots_{};
    std::array<bool, 3> rising_{};
    uint32_t change_ = 0;
    uint32_t seat_ = 0;
    Picture picture_;
    float width_ = 0;
    float height_ = 0;
    float scale_ = 1;
    uint32_t states_ = 0;
    size_t corner_ = 0;
    uint32_t under_ = 0;
    std::optional<int32_t> finger_;
    bool pressed_ = false;
    bool shown_ = false;
    bool leaving_ = false;
    int fading_ = 0;
    bool over_ = false;
    std::string why_;
    std::optional<Clock::time_point> last_press_;
    Clock::time_point next_move_;
};

}
