// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "effects/magnifier.h"

using namespace kengine;
using namespace kengine::effects;

constexpr Nanoseconds ms = 1000000;
static const std::vector<Rect> one{{0, 0, 1920, 1080}};
static const std::vector<Rect> two{{0, 0, 1920, 1080}, {1920, 0, 1600, 900}};

static Magnifier still(float zoom, Follow follow, Point at, const std::vector<Rect> &screens = one)
{
    Magnifier lens;
    lens.set({zoom, 0, follow}, at, 0);
    CHECK(!lens.step(0, screens));
    return lens;
}

static Point shiftOf(const Magnifier &lens, const std::vector<Rect> &screens = one)
{
    const View view{screens.front(), 1};
    return lens.through(view, view).shift;
}

CASE("the picture grows evenly, and the first frame is still the old one")
{
    Magnifier lens;
    CHECK(!lens.on());
    lens.set({1.2f, 180 * ms}, {960, 540}, 1000 * ms);
    CHECK(lens.on());
    CHECK(lens.step(1000 * ms, one));
    NEAR(lens.zoom(), 1, 1e-6);
    CHECK(lens.step(1090 * ms, one));
    NEAR(lens.zoom(), 1.1, 1e-6);
    CHECK(!lens.step(1180 * ms, one));
    NEAR(lens.zoom(), 1.2, 1e-6);

    lens.set({1.44f, 180 * ms}, {960, 540}, 2000 * ms);
    CHECK(lens.step(2000 * ms, one));
    CHECK(lens.step(2090 * ms, one));
    lens.set({1, 180 * ms}, {960, 540}, 2106 * ms);
    CHECK(lens.step(2180 * ms, one));
    NEAR(lens.zoom(), 1.16, 1e-4);
    CHECK(!lens.step(2270 * ms, one));
    CHECK(!lens.on());
    CHECK(lens.through({one[0], 1}, {one[0], 1}).plain());
}

CASE("the place under the cursor stays under the cursor, in whole steps")
{
    Magnifier lens = still(1.2f, Follow::Cursor, {960, 540});
    CHECK(shiftOf(lens).x == -192 && shiftOf(lens).y == -108);
    lens.cursorMoved({401.4f, 303});
    lens.step(0, one);
    CHECK(shiftOf(lens).x == -80 && shiftOf(lens).y == -60);
}

CASE("the centred lens stops at the edges")
{
    CHECK(shiftOf(still(2, Follow::Middle, {960, 540})).x == -960);
    CHECK(shiftOf(still(2, Follow::Middle, {10, 540})).x == 0);
    CHECK(shiftOf(still(2, Follow::Middle, {1900, 1000})).x == -1920);
    CHECK(shiftOf(still(2, Follow::Middle, {1900, 1000})).y == -1080);
}

CASE("the lens that ignores the cursor moves only when it is told to")
{
    Magnifier lens = still(2, Follow::Nothing, {960, 540});
    lens.cursorMoved({100, 100});
    lens.step(ms, one);
    CHECK(shiftOf(lens).x == -960);
    lens.pan({0.05f, 0}, one, 0);
    CHECK(lens.step(41 * ms, one));
    CHECK(shiftOf(lens).x == -1056);
    CHECK(!lens.step(350 * ms, one));
    CHECK(shiftOf(lens).x == -1824);
}

CASE("the lens pushed by the cursor moves only at the edges")
{
    Magnifier lens = still(2, Follow::Edges, {960, 540});
    const Point before = shiftOf(lens);
    lens.cursorMoved({900, 540});
    lens.step(ms, one);
    const Point held = shiftOf(lens);
    lens.cursorMoved({905, 540});
    lens.step(2 * ms, one);
    CHECK(shiftOf(lens).x == held.x);
    CHECK(held.x >= before.x);
    lens.cursorMoved({1919, 540});
    lens.step(3 * ms, one);
    CHECK(shiftOf(lens).x < held.x);
}

CASE("every screen shows its part of the magnified desktop")
{
    const Magnifier lens = still(2, Follow::Cursor, {2500, 100}, two);
    const View first{two[0], 1};
    const View second{two[1], 1.5f};
    CHECK(lens.room(first, two).area.right() > 1920);
    const View room = lens.room(second, two);
    CHECK(room.scale == 1.5f);
    CHECK(room.area == two[1]);
    CHECK(lens.room({{2000, 50, 100, 80}, 1}, two).area == two[1]);
    const Lens through = lens.through(second, room);
    NEAR(through.shift.x, (1920 * 2 - 2500 - 1920) * 1.5, 1e-3);
}

CASE("a part of the desktop on two screens is drawn whole")
{
    const View second{two[1], 1};
    const Magnifier near = still(2, Follow::Cursor, {1850, 100}, two);
    const View across = near.room(second, two);
    CHECK(across.area.x <= 1885 && across.area.right() >= 2685);
    const Lens through = near.through(second, across);
    NEAR(across.area.x * 2 - 1850 - 1920, through.shift.x, 1e-3);
}

CASE("the grid of pixels shows from its zoom on")
{
    CHECK(!still(14.9f, Follow::Cursor, {0, 0}).through({one[0], 1}, {one[0], 1}).grid);
    CHECK(still(15, Follow::Cursor, {0, 0}).through({one[0], 1}, {one[0], 1}).grid);
}

CHECK_MAIN
