// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"

#include <cstdint>

namespace kdengine
{
enum Edge : uint32_t {
    LeftEdge = 1,
    TopEdge = 2,
    RightEdge = 4,
    BottomEdge = 8,
};
inline constexpr uint32_t allEdges = 15;

bool opposite(uint32_t edges);

enum Adjust : uint32_t {
    SlideX = 1,
    SlideY = 2,
    FlipX = 4,
    FlipY = 8,
    ResizeX = 16,
    ResizeY = 32,
};
inline constexpr uint32_t allAdjusts = 63;

struct Placement {
    Rect beside;
    uint32_t anchor = 0;
    uint32_t gravity = 0;
    Point offset;
    uint32_t adjust = 0;
    Size size;
};

Rect placePopup(const Placement &placement, const Rect &room);
}
