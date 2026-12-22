// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "settings.h"

#include <cstdint>

namespace kengine
{
using Milliseconds = int64_t;

struct Span {
    Milliseconds begin = 0;
    Milliseconds end = 0;
    bool operator==(const Span &) const = default;
};

enum class NightMode {
    Automatic,
    Location,
    Times,
    Constant,
};

struct NightHabits {
    bool active = false;
    NightMode mode = NightMode::Automatic;
    int day = 6500;
    int night = 4500;
    double latitude = 0;
    double longitude = 0;
    int morning = 6 * 3600;
    int evening = 18 * 3600;
    int transition = 1800;

    static NightHabits read(const Settings &kwinrc);
};

struct NightPlan {
    bool daylight = false;
    Span before;
    Span next;
    int target = 6500;
    int now = 6500;
};

NightPlan nightPlan(const NightHabits &habits, Milliseconds now, int utcOffset);
Span sunSpan(Milliseconds now, int utcOffset, double latitude, double longitude, bool morning);
}
