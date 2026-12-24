// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "turn.h"

#include <algorithm>
#include <array>
#include <utility>

namespace kengine
{
namespace
{
constexpr std::array<std::string_view, turns> names{"Normal", "Rotated90", "Rotated180", "Rotated270", "Flipped", "Flipped90", "Flipped180", "Flipped270"};

template<typename Number>
std::pair<Number, Number> moved(Number x, Number y, Number width, Number height, Turn turn)
{
    switch (turn) {
    case Turn::None:
        break;
    case Turn::Quarter:
        return {y, width - x};
    case Turn::Half:
        return {width - x, height - y};
    case Turn::ThreeQuarters:
        return {height - y, x};
    case Turn::Mirrored:
        return {width - x, y};
    case Turn::MirroredQuarter:
        return {y, x};
    case Turn::MirroredHalf:
        return {x, height - y};
    case Turn::MirroredThreeQuarters:
        return {height - y, width - x};
    }
    return {x, y};
}
}

bool sideways(Turn turn)
{
    return static_cast<uint32_t>(turn) & 1;
}

Turn undone(Turn turn)
{
    return turn == Turn::Quarter ? Turn::ThreeQuarters : turn == Turn::ThreeQuarters ? Turn::Quarter : turn;
}

Extent turned(Extent size, Turn turn)
{
    return sideways(turn) ? Extent{size.height, size.width} : size;
}

Point turned(Point point, Size size, Turn turn)
{
    const auto [x, y] = moved(point.x, point.y, size.width, size.height, turn);
    return {x, y};
}

Box turned(const Box &box, Extent size, Turn turn)
{
    const auto [x, y] = moved(box.left, box.top, size.width, size.height, turn);
    const auto [acrossX, acrossY] = moved(box.right, box.bottom, size.width, size.height, turn);
    return {std::min(x, acrossX), std::min(y, acrossY), std::max(x, acrossX), std::max(y, acrossY)};
}

Region turned(const Region &region, Extent size, Turn turn)
{
    Region moved;
    for (const Box &box : region.boxes()) {
        moved.add(turned(box, size, turn));
    }
    return moved;
}

std::string_view nameOf(Turn turn)
{
    return names[static_cast<size_t>(turn)];
}

std::optional<Turn> turnNamed(std::string_view name)
{
    const auto at = std::ranges::find(names, name);
    return at == names.end() ? std::nullopt : std::optional(static_cast<Turn>(at - names.begin()));
}
}
