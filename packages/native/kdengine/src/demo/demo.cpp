/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "demo.h"

#include "picture.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <utility>

namespace demo {
namespace {

using namespace std::chrono_literals;

constexpr uint32_t home = 1;
constexpr uint32_t normal_window = 1;

enum Property : uint32_t { X = 1, Y = 2, Scale = 3, Alpha = 4, Blur = 5 };
enum State : uint32_t { Maximised = 2, Resizing = 8 };

constexpr float usual_width = 960;
constexpr float usual_height = 640;
constexpr float card_width = 320;
constexpr float card_height = 200;
constexpr float margin = 24;
constexpr float round = 28;
constexpr float dot = 56;
constexpr float dot_left = 48;
constexpr float dot_step = 84;
constexpr float dot_top = 72;
constexpr float dot_jump = 12;
constexpr uint32_t fade_time = 150000;
constexpr uint32_t dot_delay = 40000;
constexpr auto pause = 2500ms;
constexpr auto double_press = 400ms;

struct Color {
    float red;
    float green;
    float blue;
};
constexpr std::array<Color, 3> dot_colors{{{0.95f, 0.42f, 0.40f}, {0.38f, 0.72f, 0.95f}, {0.55f, 0.85f, 0.45f}}};

}

Demo::Demo(kdp::Display &display) : display_(display), channel_(display.channel())
{
    display_.listen(home, static_cast<kdp::ConnectionEvents *>(this));
}

Demo::~Demo()
{
    for (const uint32_t id : {seat_, window_, picture_.buffer, change_, dots_[0], dots_[1], dots_[2], card_, root_})
        display_.destroy(id);
    display_.flush();
    display_.listen(home, static_cast<kdp::ConnectionEvents *>(nullptr));
}

bool Demo::start()
{
    if (!display_.roundtrip(2s))
        return false;
    root_ = display_.allocate_id(kdp::ObjectType::layer);
    card_ = display_.allocate_id(kdp::ObjectType::layer);
    kdp::connection::create_layer(channel_, home, root_);
    kdp::connection::create_layer(channel_, home, card_);
    for (uint32_t &layer : dots_) {
        layer = display_.allocate_id(kdp::ObjectType::layer);
        kdp::connection::create_layer(channel_, home, layer);
    }
    change_ = display_.allocate_id(kdp::ObjectType::transaction);
    kdp::connection::create_transaction(channel_, home, change_);
    display_.listen(change_, static_cast<kdp::TransactionEvents *>(this));

    kdp::transaction::set_corners(channel_, change_, root_, round, round, round, round);
    kdp::transaction::set_clip(channel_, change_, root_, 1);
    kdp::transaction::set_parent(channel_, change_, card_, root_);
    kdp::transaction::set_size(channel_, change_, card_, card_width, card_height);
    kdp::transaction::set_color(channel_, change_, card_, 1, 1, 1, 0.35f);
    kdp::transaction::set_corners(channel_, change_, card_, round, round, round, round);
    kdp::transaction::set_property(channel_, change_, card_, Blur, 24);
    kdp::transaction::set_clip(channel_, change_, card_, 1);
    for (size_t i = 0; i < dots_.size(); ++i) {
        const Color &color = dot_colors[i];
        kdp::transaction::set_parent(channel_, change_, dots_[i], card_);
        kdp::transaction::set_size(channel_, change_, dots_[i], dot, dot);
        kdp::transaction::set_corners(channel_, change_, dots_[i], dot / 2, dot / 2, dot / 2, dot / 2);
        kdp::transaction::set_color(channel_, change_, dots_[i], color.red, color.green, color.blue, 1);
        kdp::transaction::set_property(channel_, change_, dots_[i], X, dot_left + dot_step * static_cast<float>(i));
        kdp::transaction::set_property(channel_, change_, dots_[i], Y, dot_top);
        kdp::transaction::set_input(channel_, change_, dots_[i], 1, 0, 0, 0, 0);
    }

    window_ = display_.allocate_id(kdp::ObjectType::window);
    kdp::connection::create_window(channel_, home, window_, root_, normal_window);
    display_.listen(window_, static_cast<kdp::WindowEvents *>(this));
    kdp::window::set_title(channel_, window_, "KDP");
    kdp::window::set_app(channel_, window_, "org.kernora.kdp-demo");
    kdp::window::set_limits(channel_, window_, card_width + 2 * margin, card_height + 2 * margin, 0, 0);
    seat_ = display_.allocate_id(kdp::ObjectType::seat);
    kdp::connection::get_seat(channel_, home, seat_);
    display_.listen(seat_, static_cast<kdp::SeatEvents *>(this));
    return display_.flush();
}

int Demo::run(std::optional<Clock::time_point> end)
{
    while (!over_) {
        const auto now = Clock::now();
        if (end && now >= *end)
            break;
        tick();
        if (!display_.flush()) {
            why_ = why_.empty() ? "the connection is lost" : why_;
            break;
        }
        std::optional<Clock::time_point> wake = end;
        if (shown_ && !leaving_ && !pressed_)
            wake = wake ? std::min(*wake, next_move_) : next_move_;
        int wait = -1;
        if (wake)
            wait = static_cast<int>(std::max<int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(*wake - now).count()));
        pollfd watch{display_.fd(), display_.prepare(), 0};
        const int ready = poll(&watch, 1, wait);
        if (ready < 0 && errno != EINTR) {
            why_ = "cannot wait for events";
            break;
        }
        if (ready > 0 && watch.revents & (POLLIN | POLLHUP | POLLERR) && !display_.dispatch()) {
            why_ = why_.empty() ? "the connection is lost" : why_;
            break;
        }
    }
    if (why_.empty())
        return 0;
    std::fprintf(stderr, "kdp-demo: %s\n", why_.c_str());
    return 1;
}

void Demo::spring(uint32_t layer, uint32_t property, float target, float stiffness, float damping, uint32_t delay)
{
    kdp::transaction::animate_spring(channel_, change_, layer, property, target, stiffness, damping, 0, 0, delay);
}

void Demo::curve(uint32_t layer, uint32_t property, float target)
{
    kdp::transaction::animate_curve(channel_, change_, layer, property, target, fade_time, 0.3f, 0, 0.8f, 0.15f, 0);
}

void Demo::commit()
{
    kdp::transaction::commit(channel_, change_, 0);
}

void Demo::fill()
{
    const auto width = static_cast<uint32_t>(std::lround(width_ * scale_));
    const auto height = static_cast<uint32_t>(std::lround(height_ * scale_));
    if (width == picture_.width && height == picture_.height)
        return;
    auto memory = kdp::ShmBuffer::create(static_cast<size_t>(width) * height * 4);
    if (!memory) {
        why_ = "no memory for the picture";
        over_ = true;
        return;
    }
    paint_picture(*memory, width, height);
    const uint32_t buffer = display_.allocate_id(kdp::ObjectType::buffer);
    kdp::connection::create_shm_buffer(channel_, home, buffer, memory->duplicate_fd(), 0, width, height, width * 4, xrgb8888);
    display_.listen(buffer, static_cast<kdp::BufferEvents *>(this));
    kdp::transaction::set_buffer(channel_, change_, root_, buffer, scale_);
    if (picture_.buffer)
        display_.destroy(picture_.buffer);
    picture_ = {buffer, width, height};
}

Demo::Place Demo::corner() const
{
    const float right = std::max(margin, width_ - card_width - margin);
    const float bottom = std::max(margin, height_ - card_height - margin);
    const std::array<Place, 4> corners{{{margin, margin}, {right, margin}, {right, bottom}, {margin, bottom}}};
    return corners[corner_];
}

void Demo::place()
{
    const Place at = corner();
    if (shown_) {
        spring(card_, X, at.x, 380, 0.8f);
        spring(card_, Y, at.y, 380, 0.8f);
    } else {
        kdp::transaction::set_property(channel_, change_, card_, X, at.x);
        kdp::transaction::set_property(channel_, change_, card_, Y, at.y);
    }
}

void Demo::move_on()
{
    corner_ = (corner_ + 1) % 4;
    place();
    for (size_t i = 0; i < dots_.size(); ++i) {
        rising_[i] = true;
        spring(dots_[i], Y, dot_top - dot_jump, 800, 1, dot_delay * static_cast<uint32_t>(i));
    }
    busy();
}

void Demo::busy()
{
    next_move_ = Clock::now() + pause;
}

void Demo::tick()
{
    if (shown_ && !leaving_ && !pressed_ && Clock::now() >= next_move_) {
        move_on();
        commit();
    }
}

void Demo::press(bool inside)
{
    if (inside && !leaving_) {
        pressed_ = true;
        spring(card_, Scale, 0.94f, 1400, 0.9f);
        commit();
    }
}

void Demo::lift(bool inside)
{
    if (!pressed_)
        return;
    pressed_ = false;
    spring(card_, Scale, inside ? 1.04f : 1, 380, 0.8f);
    move_on();
    commit();
}

void Demo::press_background(uint32_t serial)
{
    const auto now = Clock::now();
    if (last_press_ && now - *last_press_ <= double_press) {
        last_press_.reset();
        kdp::window::set_state(channel_, window_, Maximised, !(states_ & Maximised));
        return;
    }
    last_press_ = now;
    kdp::window::begin_move(channel_, window_, serial);
}

void Demo::leave()
{
    if (leaving_)
        return;
    leaving_ = true;
    if (!shown_) {
        over_ = true;
        return;
    }
    fading_ = 2;
    curve(root_, Scale, 0.9f);
    curve(root_, Alpha, 0);
    commit();
}

void Demo::configure(uint32_t serial, float width, float height, uint32_t states, float scale)
{
    states_ = states;
    const float wide = width > 0 ? width : width_ > 0 ? width_ : usual_width;
    const float high = height > 0 ? height : height_ > 0 ? height_ : usual_height;
    const bool resized = wide != width_ || high != height_;
    width_ = wide;
    height_ = high;
    scale_ = scale;
    kdp::window::ack_configure(channel_, window_, serial);
    if (resized)
        kdp::transaction::set_size(channel_, change_, root_, width_, height_);
    if (!shown_ || !(states & Resizing))
        fill();
    if (resized)
        place();
    if (!shown_) {
        shown_ = true;
        busy();
    }
    commit();
}

void Demo::finished(uint32_t layer, uint32_t property, float)
{
    if (leaving_ && layer == root_ && (property == Scale || property == Alpha)) {
        over_ = --fading_ == 0;
        return;
    }
    const auto at = std::ranges::find(dots_, layer);
    if (at != dots_.end() && property == Y && std::exchange(rising_[at - dots_.begin()], false)) {
        spring(layer, Y, dot_top, 380, 0.5f);
        commit();
    }
}

void Demo::close()
{
    leave();
}

void Demo::pointer_enter(uint32_t, uint32_t layer, float, float)
{
    under_ = layer;
    if (layer == card_ && !pressed_) {
        spring(card_, Scale, 1.04f, 380, 0.8f);
        commit();
    }
}

void Demo::pointer_leave(uint32_t, uint32_t layer)
{
    under_ = 0;
    if (layer == card_) {
        pressed_ = false;
        spring(card_, Scale, 1, 380, 0.8f);
        commit();
    }
}

void Demo::pointer_motion(uint64_t, float, float)
{
    busy();
}

void Demo::pointer_button(uint32_t serial, uint64_t, uint32_t button, uint32_t down)
{
    busy();
    if (button != BTN_LEFT)
        return;
    if (!down)
        lift(under_ == card_);
    else if (under_ == card_)
        press(true);
    else if (under_ == root_)
        press_background(serial);
}

void Demo::key(uint32_t, uint64_t, uint32_t key, uint32_t down)
{
    if (down && key == KEY_ESC)
        leave();
}

void Demo::touch_down(uint32_t serial, uint64_t, uint32_t layer, int32_t id, float, float)
{
    busy();
    if (finger_)
        return;
    if (layer == card_) {
        finger_ = id;
        press(true);
    } else if (layer == root_) {
        press_background(serial);
    }
}

void Demo::touch_up(uint32_t, uint64_t, int32_t id)
{
    if (finger_ == id) {
        finger_.reset();
        lift(false);
    }
}

void Demo::touch_cancel()
{
    if (std::exchange(finger_, std::nullopt)) {
        pressed_ = false;
        spring(card_, Scale, 1, 380, 0.8f);
        commit();
    }
}

void Demo::error(uint32_t object, uint32_t code, std::string_view message)
{
    why_ = "error " + std::to_string(code) + " for object " + std::to_string(object) + ": " + std::string(message);
}

void Demo::failed()
{
    why_ = "the engine refused the picture";
    over_ = true;
}

void Demo::welcome(uint32_t, uint32_t, uint32_t) {}
void Demo::done(uint32_t) {}
void Demo::deleted(uint32_t) {}
void Demo::monitor(uint32_t, std::string_view, std::string_view, std::string_view, uint32_t, uint32_t, uint32_t) {}
void Demo::output(uint32_t, float, float, float, float, float, uint32_t) {}
void Demo::output_gone(uint32_t) {}
void Demo::dmabuf(uint64_t, kdp::UniqueFd, uint32_t) {}
void Demo::released() {}
void Demo::presented(uint32_t, uint64_t, uint32_t) {}
void Demo::placed(float, float) {}

void Demo::bounds(float, float) {}
void Demo::capabilities(uint32_t) {}
void Demo::keymap(uint32_t, kdp::UniqueFd, uint32_t) {}
void Demo::repeat(uint32_t, uint32_t) {}
void Demo::pointer_axis(uint64_t, uint32_t, float, int32_t, uint32_t) {}
void Demo::keyboard_enter(uint32_t, uint32_t, std::span<const std::byte>) {}
void Demo::keyboard_leave(uint32_t, uint32_t) {}
void Demo::modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
void Demo::touch_motion(uint64_t, int32_t, float, float) {}
void Demo::selection(uint32_t, uint32_t, std::string_view) {}

}
