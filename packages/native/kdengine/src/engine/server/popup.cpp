// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "popup.h"

#include <algorithm>

namespace kdengine
{
namespace
{
enum class Side {
    Low = -1,
    Middle = 0,
    High = 1,
};

struct Line {
    float start;
    float length;
    Side anchor;
    Side gravity;
    float offset;
    float size;
    bool slide;
    bool flip;
    bool resize;
};

struct Stretch {
    float at;
    float size;
};

Side sideOf(uint32_t edges, uint32_t low, uint32_t high)
{
    return edges & low ? Side::Low : edges & high ? Side::High : Side::Middle;
}

Side other(Side side)
{
    return static_cast<Side>(-static_cast<int>(side));
}

float begin(const Line &line, Side anchor, Side gravity, float offset)
{
    const float from = line.start + line.length * static_cast<float>(static_cast<int>(anchor) + 1) / 2;
    return from - line.size * static_cast<float>(1 - static_cast<int>(gravity)) / 2 + offset;
}

Stretch fit(const Line &line, float low, float high)
{
    const auto free = [&](float at) {
        return at >= low && at + line.size <= high;
    };
    float at = begin(line, line.anchor, line.gravity, line.offset);
    if (free(at)) {
        return {at, line.size};
    }
    if (line.flip) {
        const float flipped = begin(line, other(line.anchor), other(line.gravity), -line.offset);
        if (free(flipped)) {
            return {flipped, line.size};
        }
    }
    if (line.slide) {
        at = std::max(low, std::min(at, high - line.size));
    }
    if (line.resize && !free(at)) {
        const float from = std::clamp(at, low, high - 1);
        return {from, std::max(1.0f, std::min(at + line.size, high) - from)};
    }
    return {at, line.size};
}
}

bool opposite(uint32_t edges)
{
    return (edges & LeftEdge && edges & RightEdge) || (edges & TopEdge && edges & BottomEdge);
}

Rect placePopup(const Placement &placement, const Rect &room)
{
    const Rect &beside = placement.beside;
    const uint32_t adjust = placement.adjust;
    const Stretch across = fit({beside.x, beside.width, sideOf(placement.anchor, LeftEdge, RightEdge), sideOf(placement.gravity, LeftEdge, RightEdge), placement.offset.x,
                                placement.size.width, bool(adjust & SlideX), bool(adjust & FlipX), bool(adjust & ResizeX)},
                               room.x, room.right());
    const Stretch along = fit({beside.y, beside.height, sideOf(placement.anchor, TopEdge, BottomEdge), sideOf(placement.gravity, TopEdge, BottomEdge), placement.offset.y,
                               placement.size.height, bool(adjust & SlideY), bool(adjust & FlipY), bool(adjust & ResizeY)},
                              room.y, room.bottom());
    return {across.at, along.at, across.size, along.size};
}
}
