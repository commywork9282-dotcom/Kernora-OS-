// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "geometry.h"
#include "region.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace kengine
{
enum class Turn : uint32_t {
    None,
    Quarter,
    Half,
    ThreeQuarters,
    Mirrored,
    MirroredQuarter,
    MirroredHalf,
    MirroredThreeQuarters,
};
inline constexpr uint32_t turns = 8;

struct Extent {
    int width = 0;
    int height = 0;
    bool operator==(const Extent &) const = default;
};

bool sideways(Turn turn);
Turn undone(Turn turn);
Extent turned(Extent size, Turn turn);
Point turned(Point point, Size size, Turn turn);
Box turned(const Box &box, Extent size, Turn turn);
Region turned(const Region &region, Extent size, Turn turn);
std::string_view nameOf(Turn turn);
std::optional<Turn> turnNamed(std::string_view name);
}
