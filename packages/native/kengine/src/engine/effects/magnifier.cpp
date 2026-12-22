// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "magnifier.h"

#include <algorithm>
#include <cmath>

namespace kengine::effects
{
namespace
{
constexpr Nanoseconds panStep = 40000000;
constexpr Nanoseconds panDuration = 350000000;
constexpr int panSteps = 9;
constexpr int edgeReach = 4;
constexpr float slack = 0.001f;

Rect around(const std::vector<Rect> &screens)
{
    Rect all;
    for (const Rect &screen : screens) {
        all = all.united(screen);
    }
    return all;
}

Point rounded(Point point)
{
    return {std::round(point.x), std::round(point.y)};
}

float cut(double value)
{
    return static_cast<float>(std::trunc(value));
}
}

void Magnifier::set(const Magnification &wish, Point cursor, Nanoseconds now)
{
    const bool moving = m_zoom != m_wish.zoom;
    m_wish = wish;
    m_from = m_zoom;
    m_start = moving ? m_last : now;
    m_pointer = cursor;
    m_cursor = rounded(cursor);
    if (wish.follow == Follow::Nothing) {
        m_held = m_cursor;
    }
}

void Magnifier::pan(Point share, const std::vector<Rect> &screens, Nanoseconds now)
{
    const Rect all = around(screens);
    const auto by = [this](float part, float whole) {
        return part == 0 ? 0 : std::copysign(std::max(1.0f, whole / static_cast<float>(m_zoom) * std::abs(part)), part);
    };
    m_pan = Pan{{by(share.x, all.width), by(share.y, all.height)}, now, 0};
}

void Magnifier::cursorMoved(Point cursor)
{
    if (cursor.x != m_pointer.x || cursor.y != m_pointer.y) {
        m_pointer = cursor;
        m_cursor = rounded(cursor);
    }
}

bool Magnifier::step(Nanoseconds now, const std::vector<Rect> &screens)
{
    m_last = now;
    if (m_zoom != m_wish.zoom) {
        const double part = m_wish.duration > 0 ? std::clamp(static_cast<double>(now - m_start) / static_cast<double>(m_wish.duration), 0.0, 1.0) : 1;
        m_zoom = part < 1 ? m_from + (m_wish.zoom - m_from) * part : m_wish.zoom;
    }
    if (m_pan) {
        const Rect all = around(screens);
        const Nanoseconds gone = now - m_pan->start;
        const int due = gone >= panDuration ? panSteps : static_cast<int>(std::max<Nanoseconds>(gone, 0) / panStep);
        for (; m_pan->done < due; ++m_pan->done) {
            m_held = {cut(std::clamp(m_held.x + m_pan->by.x, 0.0f, all.width)), cut(std::clamp(m_held.y + m_pan->by.y, 0.0f, all.height))};
            m_cursor = m_held;
        }
        if (due == panSteps) {
            m_pan.reset();
        }
    }
    aim(screens);
    return m_zoom != m_wish.zoom || m_pan;
}

void Magnifier::aim(const std::vector<Rect> &screens)
{
    if (m_zoom == 1) {
        m_shift = {};
        return;
    }
    const auto pinned = [this](Point point) {
        return Point{-cut(point.x * (m_zoom - 1)), -cut(point.y * (m_zoom - 1))};
    };
    const Rect all = around(screens);
    const auto centred = [this](float whole, float at) {
        return std::min(0.0f, std::max(cut(whole - whole * m_zoom), cut(std::floor(whole / 2) - at * m_zoom)));
    };
    switch (m_wish.follow) {
    case Follow::Cursor:
        m_shift = pinned(m_cursor);
        m_held = m_cursor;
        break;
    case Follow::Middle:
        m_held = m_cursor;
        [[fallthrough]];
    case Follow::Nothing:
        m_shift = {centred(all.width, m_held.x), centred(all.height, m_held.y)};
        break;
    case Follow::Edges: {
        const Point seen{cut(m_cursor.x * m_zoom - m_held.x * (m_zoom - 1)), cut(m_cursor.y * m_zoom - m_held.y * (m_zoom - 1))};
        const auto nearest = std::ranges::min_element(screens, {}, [seen](const Rect &screen) {
            const float x = seen.x - std::clamp(seen.x, screen.x, screen.right());
            const float y = seen.y - std::clamp(seen.y, screen.y, screen.bottom());
            return x * x + y * y;
        });
        if (nearest != screens.end()) {
            const auto pushed = [this](float at, float low, float high) {
                const float past = at < low + edgeReach ? at - edgeReach - low : at > high - edgeReach ? at + edgeReach - high : 0;
                return cut(past / m_zoom);
            };
            const Point middle{nearest->x + nearest->width / 2, nearest->y + nearest->height / 2};
            const auto next = [&](Point point) {
                return std::ranges::any_of(screens, [point](const Rect &screen) {
                    return screen.contains(point);
                });
            };
            const Point by{pushed(seen.x, nearest->x, nearest->right()), pushed(seen.y, nearest->y, nearest->bottom())};
            if (by.x != 0 && !next({by.x < 0 ? nearest->x - 1 : nearest->right() + 1, middle.y})) {
                m_held.x += by.x;
            }
            if (by.y != 0 && !next({middle.x, by.y < 0 ? nearest->y - 1 : nearest->bottom() + 1})) {
                m_held.y += by.y;
            }
        }
        m_shift = pinned(m_held);
        break;
    }
    }
}

bool Magnifier::on() const
{
    return m_zoom != 1 || m_wish.zoom != 1;
}

float Magnifier::zoom() const
{
    return static_cast<float>(m_zoom);
}

View Magnifier::room(const View &view, const std::vector<Rect> &screens) const
{
    if (m_zoom == 1) {
        return view;
    }
    const auto zoom = static_cast<float>(m_zoom);
    const Rect seen{(view.area.x - m_shift.x) / zoom, (view.area.y - m_shift.y) / zoom, view.area.width / zoom, view.area.height / zoom};
    const auto holds = [&seen](const Rect &whole) {
        return seen.x >= whole.x - slack && seen.y >= whole.y - slack && seen.right() <= whole.right() + slack && seen.bottom() <= whole.bottom() + slack;
    };
    if (holds(view.area)) {
        return view;
    }
    if (const auto screen = std::ranges::find_if(screens, holds); screen != screens.end()) {
        return {*screen, view.scale};
    }
    const auto low = [&view](float at, float from) {
        return from + (std::floor((at - from) * view.scale) - 1) / view.scale;
    };
    const auto high = [&view](float at, float from) {
        return from + (std::ceil((at - from) * view.scale) + 1) / view.scale;
    };
    const Point first{low(seen.x, view.area.x), low(seen.y, view.area.y)};
    return {{first.x, first.y, high(seen.right(), view.area.x) - first.x, high(seen.bottom(), view.area.y) - first.y}, view.scale};
}

Lens Magnifier::through(const View &view, const View &room) const
{
    Lens lens;
    lens.zoom = static_cast<float>(m_zoom);
    lens.shift = {static_cast<float>(room.area.x * m_zoom + m_shift.x - view.area.x) * view.scale, static_cast<float>(room.area.y * m_zoom + m_shift.y - view.area.y) * view.scale};
    lens.grid = m_zoom >= m_wish.grid;
    lens.pointer = m_wish.pointer;
    return lens;
}
}
