// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"
#include "../motion.h"

#include <optional>
#include <vector>

namespace kengine
{
struct Snapping {
    bool tiles = true;
    bool maximises = true;
    float corner = 0.25f;
    float screenZone = 10;
    float windowZone = 10;
    float middleZone = 0;
    bool onlyOverlapping = false;
    bool fillsFromEdge = true;
    float pullDistance = 10;
    Nanoseconds pullTime = 500'000'000;
    Nanoseconds doubleClick = 400'000'000;
    bool operator==(const Snapping &) const = default;
};

struct Surroundings {
    Rect space;
    std::vector<Rect> others;
};

Point snappedMove(const Snapping &snapping, const Surroundings &around, const Rect &window, bool wide, bool high);
Rect snappedPull(const Snapping &snapping, const Surroundings &around, const Rect &window, uint32_t edges);

struct Ground {
    std::vector<Rect> screens;
    std::vector<Rect> struts;

    Rect whole() const;
    Rect work() const;
};

bool astray(const Ground &ground, const Rect &window, const Borders &borders, bool pulled);
std::optional<Point> reachableMove(const Ground &ground, const Rect &window, float bar);
std::optional<Rect> reachablePull(const Ground &ground, const Rect &window, uint32_t edges, float bar);
}
