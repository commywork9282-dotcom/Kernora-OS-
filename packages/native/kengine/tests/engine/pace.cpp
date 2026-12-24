// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "pace.h"

using namespace kengine;

namespace
{
constexpr Nanoseconds millisecond = 1000000;
constexpr Nanoseconds interval = 16 * millisecond;
constexpr Nanoseconds handover = 2 * millisecond;
constexpr Nanoseconds shown = 1000 * millisecond;

Pace known(Nanoseconds cost)
{
    Pace pace;
    for (int frame = 0; frame < 5; ++frame) {
        pace.took(cost);
    }
    return pace;
}
}

CASE("a frame begins as late as it can and still be ready")
{
    const Pace pace = known(4 * millisecond);
    CHECK(pace.begin(shown, shown, interval, handover) == shown + 9 * millisecond);
    CHECK(pace.begin(shown + 8 * millisecond, shown, interval, handover) == shown + 9 * millisecond);
    CHECK(pace.begin(shown + 5 * interval + millisecond, shown, interval, handover) == shown + 5 * interval + 9 * millisecond);
}

CASE("a frame that is late already begins at once")
{
    const Pace pace = known(4 * millisecond);
    CHECK(pace.begin(shown + 12 * millisecond, shown, interval, handover) == shown + 12 * millisecond);
    CHECK(known(14 * millisecond).begin(shown, shown, interval, handover) == shown);
    CHECK(known(400 * millisecond).begin(shown, shown, interval, handover) == shown);
}

CASE("nothing waits as long as the cost or the beat of the screen is not known")
{
    Pace pace;
    for (int frame = 0; frame < 4; ++frame) {
        pace.took(millisecond);
        CHECK(pace.begin(shown, shown, interval, handover) == shown);
    }
    pace.took(millisecond);
    CHECK(pace.begin(shown, shown, interval, handover) == shown + 12 * millisecond);
    CHECK(pace.begin(shown, 0, interval, handover) == shown);
    CHECK(pace.begin(shown - 1, shown, interval, handover) == shown - 1);
    CHECK(pace.begin(shown, shown, 0, handover) == shown);
}

CASE("after a rest the first frame begins at once")
{
    const Pace pace = known(4 * millisecond);
    const Nanoseconds after = shown + 101 * interval;
    CHECK(pace.begin(after, shown, interval, handover) == after);
}

CASE("one slow frame is remembered for thirty more")
{
    Pace pace = known(2 * millisecond);
    pace.took(9 * millisecond);
    CHECK(pace.expected() == 9 * millisecond);
    for (int frame = 0; frame < 29; ++frame) {
        pace.took(2 * millisecond);
        CHECK(pace.expected() == 9 * millisecond);
    }
    pace.took(2 * millisecond);
    CHECK(pace.expected() == 2 * millisecond);
}

CHECK_MAIN
