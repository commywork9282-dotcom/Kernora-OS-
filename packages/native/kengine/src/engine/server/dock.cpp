// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dock.h"

#include <algorithm>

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

Rect strutOf(const Dock &dock, const Rect &room, const Rect &place)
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
    return strut;
}
}
