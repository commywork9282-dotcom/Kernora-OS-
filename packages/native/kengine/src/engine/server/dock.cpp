// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dock.h"

#include <algorithm>
#include <cmath>

namespace kengine
{
namespace
{
struct Side {
    bool near;
    bool far;
    float nearMargin;
    float farMargin;
};

Side across(const Dock &dock)
{
    return {bool(dock.edges & LeftEdge), bool(dock.edges & RightEdge), dock.margins.left, dock.margins.right};
}

Side along(const Dock &dock)
{
    return {bool(dock.edges & TopEdge), bool(dock.edges & BottomEdge), dock.margins.top, dock.margins.bottom};
}

float length(const Side &side, float wanted, float room)
{
    return wanted <= 0 && side.near && side.far ? std::max(1.0f, room - side.nearMargin - side.farMargin) : wanted;
}

float place(const Side &side, float start, float room, float length)
{
    if (side.near == side.far) {
        const float before = side.near ? side.nearMargin : 0;
        const float after = side.far ? side.farMargin : 0;
        return start + before + (room - before - after - length) / 2;
    }
    return side.near ? start + side.nearMargin : start + room - side.farMargin - length;
}

uint32_t reservingEdge(uint32_t edges)
{
    for (const uint32_t edge : {LeftEdge, TopEdge, RightEdge, BottomEdge}) {
        const uint32_t beside = edge & (LeftEdge | RightEdge) ? TopEdge | BottomEdge : LeftEdge | RightEdge;
        if (edges == edge || edges == (edge | beside)) {
            return edge;
        }
    }
    return 0;
}
}

Size dockSize(const Dock &dock, const Rect &room)
{
    return {length(across(dock), dock.size.width, room.width), length(along(dock), dock.size.height, room.height)};
}

Point dockPlace(const Dock &dock, const Rect &room, Size size)
{
    return {place(across(dock), room.x, room.width, size.width), place(along(dock), room.y, room.height, size.height)};
}

Rect roomBeside(const Dock &dock, const Rect &room)
{
    Rect left = room;
    switch (reservingEdge(dock.edges)) {
    case LeftEdge: {
        const float taken = std::clamp(dock.reserve + dock.margins.left, 0.0f, room.width);
        left.x += taken;
        left.width -= taken;
        break;
    }
    case TopEdge: {
        const float taken = std::clamp(dock.reserve + dock.margins.top, 0.0f, room.height);
        left.y += taken;
        left.height -= taken;
        break;
    }
    case RightEdge:
        left.width -= std::clamp(dock.reserve + dock.margins.right, 0.0f, room.width);
        break;
    case BottomEdge:
        left.height -= std::clamp(dock.reserve + dock.margins.bottom, 0.0f, room.height);
        break;
    default:
        break;
    }
    return left;
}

Strut strutOf(const Dock &dock, const Rect &room, const Rect &place)
{
    const Rect left = roomBeside(dock, room);
    const bool upright = left.width == room.width;
    Rect strut = upright ? Rect{place.x, room.y, place.width, room.height - left.height} : Rect{room.x, place.y, room.width - left.width, place.height};
    const uint32_t edge = reservingEdge(dock.edges);
    if (edge == RightEdge) {
        strut.x = left.right();
    } else if (edge == BottomEdge) {
        strut.y = left.bottom();
    }
    return {strut, edge};
}

namespace
{
struct Sides {
    float left;
    float top;
    float right;
    float bottom;
};

Sides sidesFor(const Rect &window, const Rect &screen, const std::vector<Strut> &struts)
{
    Sides free{screen.x, screen.y, screen.right(), screen.bottom()};
    const Rect tall{std::trunc(window.x), screen.y, std::trunc(window.width), screen.height};
    const Rect wide{screen.x, std::trunc(window.y), screen.width, std::trunc(window.height)};
    for (const Strut &strut : struts) {
        const float left = std::round(strut.place.x);
        const float top = std::round(strut.place.y);
        const Rect whole{left, top, std::round(strut.place.right()) - left, std::round(strut.place.bottom()) - top};
        const Rect cut = whole.intersected(strut.edge & (LeftEdge | RightEdge) ? wide : tall);
        if (cut.empty()) {
            continue;
        }
        switch (strut.edge) {
        case LeftEdge: free.left = std::max(free.left, cut.right()); break;
        case TopEdge: free.top = std::max(free.top, cut.bottom()); break;
        case RightEdge: free.right = std::min(free.right, cut.x); break;
        case BottomEdge: free.bottom = std::min(free.bottom, cut.y); break;
        default: break;
        }
    }
    return free;
}

struct Span {
    float low;
    float length;
    float high() const { return low + length; }
};

Span held(const Span &old, float shift, const Span &before, const Span &now, const Span &screen)
{
    Span span{old.low + shift, old.length};
    const bool inLow = old.low >= before.low;
    const bool inHigh = old.high() <= before.high();
    bool onLow = old.low == before.low && span.low != now.low;
    bool onHigh = old.high() == before.high() && span.high() != now.high();
    if (onLow && onHigh) {
        onLow = onHigh = false;
    }
    const bool toLow = (inLow && span.low < now.low) || onLow;
    const bool toHigh = (inHigh && span.high() > now.high()) || onHigh;
    if (toLow) {
        span.low = now.low;
    }
    if (toHigh) {
        span.low = std::min(now.high(), screen.high() - 1) + 1 - span.length;
    }
    if (inLow && span.low < now.low) {
        span = {now.low, span.high() - now.low};
    }
    return span;
}
}

Rect refitted(const Rect &window, const Rect &before, const std::vector<Strut> &strutsBefore, const Rect &now, const std::vector<Strut> &struts)
{
    const Point shift{now.x - before.x, now.y - before.y};
    const Rect moved{window.x + shift.x, window.y + shift.y, window.width, window.height};
    const Sides old = sidesFor(window, before, strutsBefore);
    const Sides free = sidesFor(moved, now, struts);
    Span across = held({window.x, window.width}, shift.x, {old.left, old.right - old.left}, {free.left, free.right - free.left}, {now.x, now.width});
    Span along = held({window.y, window.height}, shift.y, {old.top, old.bottom - old.top}, {free.top, free.bottom - free.top}, {now.y, now.height});
    if (across.low > now.right()) {
        across.low = now.right() - now.width / 4;
    } else if (across.high() < now.x) {
        across.low = now.x + now.width / 4 - across.length;
    }
    if (along.low > now.bottom()) {
        along.low = now.bottom() - now.height / 4;
    } else if (along.high() < now.y) {
        along.low = now.y + now.width / 4 - along.length;
    }
    return {across.low, along.low, across.length, along.length};
}
}
