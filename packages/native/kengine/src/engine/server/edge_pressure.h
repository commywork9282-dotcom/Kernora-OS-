// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "geometry.h"
#include "motion.h"

#include <cmath>
#include <optional>

namespace kengine
{
struct EdgePressure {
    enum Contact { Wait, Push, Trigger };
    std::optional<Nanoseconds> first;
    std::optional<Nanoseconds> last;
    Point spot;

    Contact press(Nanoseconds time, Point at, Nanoseconds delay, Nanoseconds cooldown, bool immediate)
    {
        if (last && time - *last < cooldown - delay) {
            last = time;
            return Wait;
        }
        const bool jumped = far(at);
        const bool initial = !first || time - *first > cooldown;
        if (initial) {
            first = time;
        }
        spot = at;
        if (!immediate && (initial || jumped || time - *first < delay)) {
            return Push;
        }
        first.reset();
        last = time;
        return Trigger;
    }

    void leave(Point at)
    {
        if (far(at)) {
            first.reset();
        }
    }

    bool far(Point at) const
    {
        return std::abs(at.x - spot.x) + std::abs(at.y - spot.y) > 30;
    }
};
}
