// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "region.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <random>
#include <vector>

using namespace kdengine;

static void checkWellFormed(const Region &region)
{
    const std::vector<Box> &boxes = region.boxes();
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        CHECK(!boxes[i].empty());
        if (i > 0) {
            const Box &first = boxes[i - 1];
            const Box &second = boxes[i];
            CHECK(first.top < second.top || (first.top == second.top && first.left <= second.left));
            const bool overlap = first.top < second.bottom && second.top < first.bottom && first.left < second.right && second.left < first.right;
            CHECK(!overlap);
        }
    }
}

CASE("a box has no right or bottom edge, and an empty box adds nothing")
{
    CHECK(Box(0, 0, 0, 5).empty());
    CHECK(Box(0, 0, 5, 0).empty());
    CHECK(Box(5, 0, 1, 5).empty());
    CHECK(Box(0, 5, 5, 1).empty());
    CHECK(!Box(0, 0, 5, 5).empty());
    Region r(Box(0, 0, 10, 10));
    CHECK(r.contains(0, 0));
    CHECK(r.contains(9, 9));
    CHECK(!r.contains(10, 0));
    CHECK(!r.contains(0, 10));
    CHECK(!r.contains(-1, 0));
    Region empty;
    empty.add(Box(3, 3, 3, 9));
    empty.add(Box(9, 3, 3, 9));
    CHECK(empty.empty());
    CHECK(empty.boxes().empty());
    CHECK(empty.area() == 0);
    CHECK(empty.bounds() == Box{});
}

CASE("boxes are sorted, non-empty and never overlap")
{
    Region r;
    r.add(Box(0, 10, 20, 20));
    r.add(Box(0, 0, 20, 10));
    r.add(Box(0, 20, 20, 30));
    checkWellFormed(r);
    CHECK(r.boxes().size() == 1);
    CHECK(r.boxes()[0] == (Box{0, 0, 20, 30}));
    Region split;
    split.add(Box(0, 0, 10, 10));
    split.add(Box(10, 0, 20, 10));
    checkWellFormed(split);
    CHECK(split.boxes().size() == 1);
    CHECK(split.boxes()[0] == (Box{0, 0, 20, 10}));
    Region apart;
    apart.add(Box(0, 0, 5, 5));
    apart.add(Box(10, 0, 15, 5));
    apart.add(Box(0, 7, 5, 12));
    checkWellFormed(apart);
    CHECK(apart.boxes().size() == 3);
    if (apart.boxes().size() == 3) {
        CHECK(apart.boxes()[0].top == 0 && apart.boxes()[0].left == 0);
        CHECK(apart.boxes()[1].top == 0 && apart.boxes()[1].left == 10);
        CHECK(apart.boxes()[2].top == 7 && apart.boxes()[2].left == 0);
    }
    for (const Box &box : apart.boxes()) {
        CHECK(!box.empty());
    }
}

CASE("the same area always gives the same list")
{
    const std::vector<Box> parts{Box(0, 0, 10, 10), Box(10, 0, 20, 10), Box(0, 10, 20, 15), Box(4, 5, 8, 20), Box(30, 30, 40, 40)};
    Region forward;
    for (const Box &box : parts) {
        forward.add(box);
    }
    Region backward;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        backward.add(*it);
    }
    CHECK(forward.boxes() == backward.boxes());
    Region built;
    for (const Box &box : forward.boxes()) {
        built.add(box);
    }
    CHECK(built.boxes() == forward.boxes());
    Region all;
    all.add(forward);
    CHECK(all.boxes() == forward.boxes());
}

CASE("take removes area and can empty the region")
{
    Region r(Box(0, 0, 10, 10));
    r.take(Box(3, 3, 7, 7));
    checkWellFormed(r);
    CHECK(!r.contains(5, 5));
    CHECK(r.contains(2, 5));
    CHECK(r.contains(8, 5));
    CHECK(r.contains(5, 2));
    CHECK(r.contains(5, 8));
    CHECK(r.area() == 100 - 16);
    r.take(Box(0, 0, 10, 10));
    CHECK(r.empty());
    Region left(Box(0, 0, 10, 10));
    left.take(Box(-5, -5, 20, 20));
    CHECK(left.empty());
    Region inside(Box(0, 0, 10, 10));
    inside.take(Box(12, 12, 15, 15));
    CHECK(inside.area() == 100);
}

CASE("clip keeps only the shared area")
{
    Region r(Box(0, 0, 10, 10));
    r.clip(Box(5, 5, 20, 20));
    checkWellFormed(r);
    CHECK(r.boxes().size() == 1);
    CHECK(r.boxes()[0] == (Box{5, 5, 10, 10}));
    r.clip(Box(30, 30, 40, 40));
    CHECK(r.empty());
    Region left(Box(0, 0, 10, 10));
    left.clip(Box(1, 1, 1, 5));
    CHECK(left.empty());
    Region against(Box(0, 0, 10, 10));
    against.add(Box(20, 0, 30, 10));
    Region mask;
    mask.add(Box(5, 0, 25, 10));
    against.clip(mask);
    checkWellFormed(against);
    CHECK(against.area() == 100);
    CHECK(against.contains(5, 5));
    CHECK(against.contains(24, 5));
    CHECK(!against.contains(4, 5));
    CHECK(!against.contains(25, 5));
}

CASE("add, take and clip regions agree with a cell field")
{
    Region base;
    base.add(Box(0, 0, 10, 10));
    base.add(Box(2, 4, 12, 14));
    Region other;
    other.add(Box(5, 0, 15, 8));
    other.add(Box(0, 12, 3, 16));
    Region added = base;
    added.add(other);
    checkWellFormed(added);
    Region removed = base;
    removed.take(other);
    checkWellFormed(removed);
    Region clipped = base;
    clipped.clip(other);
    checkWellFormed(clipped);
    for (int y = -1; y < 18; ++y) {
        for (int x = -1; x < 18; ++x) {
            const bool inBase = base.contains(x, y);
            const bool inOther = other.contains(x, y);
            CHECK(added.contains(x, y) == (inBase || inOther));
            CHECK(removed.contains(x, y) == (inBase && !inOther));
            CHECK(clipped.contains(x, y) == (inBase && inOther));
        }
    }
}

CASE("covers and bounds")
{
    Region r;
    CHECK(r.covers(Box(0, 0, 0, 0)));
    CHECK(r.covers(Box(5, 5, 1, 1)));
    CHECK(!r.covers(Box(0, 0, 1, 1)));
    r.add(Box(0, 0, 10, 10));
    r.add(Box(10, 0, 20, 10));
    CHECK(r.covers(Box(0, 0, 20, 10)));
    CHECK(r.covers(Box(5, 5, 15, 5)));
    CHECK(!r.covers(Box(0, 0, 20, 11)));
    CHECK(r.bounds() == (Box{0, 0, 20, 10}));
    Region gap(Box(0, 0, 10, 10));
    gap.add(Box(20, 20, 30, 30));
    CHECK(gap.bounds() == (Box{0, 0, 30, 30}));
    CHECK(!gap.covers(Box(15, 15, 16, 16)));
    Region covered(Box(0, 0, 10, 10));
    covered.add(Box(5, 5, 15, 15));
    CHECK(!covered.covers(Box(0, 0, 15, 15)));
    CHECK(covered.covers(Box(5, 5, 10, 10)));
    CHECK(covered.covers(Box(5, 0, 10, 15)));
    CHECK(!covered.covers(Box(20, 20, 21, 21)));
}

CASE("move never overflows")
{
    Region r(Box(-10, -10, 10, 10));
    r.move(5, -7);
    CHECK(r.boxes()[0] == (Box{-5, -17, 15, 3}));
    Region far(Box(INT_MAX - 10, INT_MAX - 10, INT_MAX, INT_MAX));
    far.move(4, 6);
    checkWellFormed(far);
    CHECK(far.boxes().size() == 1);
    CHECK(far.bounds() == (Box{INT_MAX - 6, INT_MAX - 4, INT_MAX, INT_MAX}));
    far.move(INT_MAX, 0);
    CHECK(far.empty());
    Region low(Box(INT_MIN, INT_MIN, 10, 10));
    low.move(INT_MIN, INT_MIN);
    CHECK(!low.empty());
    checkWellFormed(low);
    if (!low.boxes().empty()) {
        CHECK(low.boxes()[0] == (Box{INT_MIN, INT_MIN, INT_MIN + 10, INT_MIN + 10}));
    }
    Region hit(Box(0, 0, 10, 10));
    hit.add(Box(20, 0, 30, 10));
    hit.move(1000, 0);
    CHECK(hit.boxes().size() == 2);
    CHECK(hit.boxes()[0] == (Box{1000, 0, 1010, 10}));
}

CASE("2000 random steps agree with a cell field")
{
    std::mt19937 rng(0x5eed1234u);
    auto coord = [&rng]() { return static_cast<int>(rng() % 65); };
    auto makeBox = [&rng, &coord]() {
        const int x1 = coord();
        const int y1 = coord();
        const int x2 = coord();
        const int y2 = coord();
        return Box{std::min(x1, x2), std::min(y1, y2), std::max(x1, x2), std::max(y1, y2)};
    };
    Region region;
    std::vector<std::vector<bool>> field(80, std::vector<bool>(80, false));
    const int offset = 8;
    for (int step = 0; step < 2000; ++step) {
        const unsigned action = rng() % 4;
        const char *last = "add";
        if (action == 0) {
            const Box box = makeBox();
            region.add(box);
            for (int y = std::max(0, box.top + offset); y < std::min(80, box.bottom + offset); ++y) {
                for (int x = std::max(0, box.left + offset); x < std::min(80, box.right + offset); ++x) {
                    field[y][x] = true;
                }
            }
        } else if (action == 1) {
            const Box box = makeBox();
            region.take(box);
            for (int y = std::max(0, box.top + offset); y < std::min(80, box.bottom + offset); ++y) {
                for (int x = std::max(0, box.left + offset); x < std::min(80, box.right + offset); ++x) {
                    field[y][x] = false;
                }
            }
        } else if (action == 2) {
            const Box box = makeBox();
            region.clip(box);
            for (int y = 0; y < 80; ++y) {
                for (int x = 0; x < 80; ++x) {
                    const int px = x - offset;
                    const int py = y - offset;
                    if (!(px >= box.left && px < box.right && py >= box.top && py < box.bottom)) {
                        field[y][x] = false;
                    }
                }
            }
        } else {
            const int dx = coord() - 32;
            const int dy = coord() - 32;
            region.move(dx, dy);
            region.clip(Box{-offset, -offset, 80 - offset, 80 - offset});
            std::vector<std::vector<bool>> next(80, std::vector<bool>(80, false));
            for (int y = 0; y < 80; ++y) {
                for (int x = 0; x < 80; ++x) {
                    if (!field[y][x]) {
                        continue;
                    }
                    const int tx = x + dx;
                    const int ty = y + dy;
                    if (tx >= 0 && tx < 80 && ty >= 0 && ty < 80) {
                        next[ty][tx] = true;
                    }
                }
            }
            field = std::move(next);
        }
        if (step % 25 == 0 || step == 1999) {
            checkWellFormed(region);
            long long count = 0;
            for (int y = 0; y < 80; ++y) {
                for (int x = 0; x < 80; ++x) {
                    const bool got = region.contains(x - offset, y - offset);
                    if (got != field[y][x]) {
                        CHECK(got == field[y][x]);
                        std::cerr << "step " << step << " last " << last << " at " << x - offset << ',' << y - offset << '\n';
                        CHECK(false);
                    }
                    if (got) {
                        ++count;
                    }
                }
            }
            CHECK(region.area() == count);
            std::vector<Box> shuffled = region.boxes();
            std::shuffle(shuffled.begin(), shuffled.end(), rng);
            Region rebuilt;
            for (const Box &box : shuffled) {
                rebuilt.add(box);
            }
            CHECK(rebuilt.boxes() == region.boxes());
        }
    }
}

CHECK_MAIN
