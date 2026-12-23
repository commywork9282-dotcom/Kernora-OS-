// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "effects/shaker.h"

using namespace kengine;
using namespace kengine::effects;

constexpr Nanoseconds ms = 1000000;

static int turns(Shaker &shaker, int most, float reach, Nanoseconds pause, Nanoseconds start = 0)
{
    for (int turn = 0; turn < most; ++turn) {
        const Nanoseconds now = start + turn * pause;
        if (shaker.moved({turn % 2 ? reach : 0, 10}, now, now)) {
            return turn;
        }
    }
    return -1;
}

CASE("a cursor shaken four times across grows")
{
    Shaker shaker;
    CHECK(turns(shaker, 20, 200, 50 * ms) == -1);
    shaker.set(Shaking{}, 0);
    CHECK(turns(shaker, 20, 200, 50 * ms) == 5);
    CHECK(shaker.step(250 * ms));
    NEAR(shaker.size(), 1, 0);
    CHECK(shaker.step(300 * ms));
    NEAR(shaker.size(), 1 + 2 * 4 * 0.25 * 0.25 * 0.25, 1e-6);
    CHECK(shaker.step(350 * ms));
    NEAR(shaker.size(), 2, 1e-6);
    CHECK(shaker.step(450 * ms));
    NEAR(shaker.size(), 3, 0);
    CHECK(shaker.step(2249 * ms));
    NEAR(shaker.size(), 3, 0);
    CHECK(shaker.step(2250 * ms));
    CHECK(shaker.step(2350 * ms));
    NEAR(shaker.size(), 2, 1e-6);
    CHECK(!shaker.step(2450 * ms));
    NEAR(shaker.size(), 1, 0);
}

CASE("slow, small and straight ways are no shaking")
{
    Shaker shaker;
    shaker.set(Shaking{}, 0);
    CHECK(turns(shaker, 60, 200, 260 * ms) == -1);
    shaker.forget();
    CHECK(turns(shaker, 60, 60, 20 * ms, 100000 * ms) == -1);
    shaker.forget();
    for (int i = 0; i < 100; ++i) {
        CHECK(!shaker.moved({static_cast<float>(i * 30), 0}, 200000 * ms + i * ms, 0));
    }
}

CASE("shaking on makes it larger still, and forgetting starts anew")
{
    Shaker shaker;
    shaker.set(Shaking{}, 0);
    NEAR(shaker.largest(), 11, 0);
    CHECK(turns(shaker, 20, 200, 20 * ms) == 5);
    shaker.step(400 * ms);
    CHECK(turns(shaker, 20, 200, 20 * ms, 400 * ms) == 5);
    shaker.step(800 * ms);
    NEAR(shaker.size(), 4, 0);
    CHECK(turns(shaker, 4, 200, 20 * ms, 900 * ms) == -1);
    shaker.forget();
    CHECK(turns(shaker, 5, 200, 20 * ms, 1000 * ms) == -1);
    shaker.set(std::nullopt, 1100 * ms);
    CHECK(!shaker.on());
    CHECK(shaker.step(1200 * ms));
    NEAR(shaker.size(), 2.5, 1e-6);
    CHECK(!shaker.step(1300 * ms));
}

CHECK_MAIN
