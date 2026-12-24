// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"

#include "server/dock.h"

#include <iostream>

using namespace kengine;

namespace
{
const Rect first{0, 0, 1829, 1029};
const Rect second{1829, 0, 1024, 768};
const Rect alone{0, 0, 1024, 768};
const Strut above{{0, 0, 1024, 36}, TopEdge};
const Strut below{{0, 712, 1024, 56}, BottomEdge};

bool gives(const Rect &window, const Rect &before, const std::vector<Strut> &old, const Rect &now, const std::vector<Strut> &struts, const Rect &wanted)
{
    const Rect got = refitted(window, before, old, now, struts);
    const bool equal = std::abs(got.x - wanted.x) < 0.01f && std::abs(got.y - wanted.y) < 0.01f && std::abs(got.width - wanted.width) < 0.01f && std::abs(got.height - wanted.height) < 0.01f;
    if (!equal) {
        std::cerr << got.x << ' ' << got.y << ' ' << got.width << ' ' << got.height << '\n';
    }
    return equal;
}
}

CASE("a window that filled the screen gives way to panels that come one after the other")
{
    CHECK(gives({0, 0, 1024, 768}, alone, {}, alone, {below}, {0, 0, 1024, 713}));
    CHECK(gives({0, 0, 1024, 713}, alone, {below}, alone, {below, above}, {0, 36, 1024, 713}));
    CHECK(gives({0, 36, 1024, 713}, alone, {below, above}, alone, {below}, {0, 0, 1024, 713}));
}

CASE("a window keeps the side of the screen it stood at")
{
    CHECK(gives({805, 100, 1024, 600}, first, {}, alone, {}, {0, 100, 1024, 600}));
    CHECK(gives({1229, 100, 600, 400}, first, {}, alone, {}, {424, 100, 600, 400}));
    CHECK(gives({1829, 100, 600, 400}, second, {}, first, {}, {0, 100, 600, 400}));
    CHECK(gives({0, 100, 1024, 400}, alone, {}, first, {}, {805, 100, 1024, 400}));
    CHECK(gives({1829, 0, 1024, 768}, second, {}, first, {}, {805, 261, 1024, 768}));
    CHECK(gives({0, 100, 600, 400}, alone, {}, first, {}, {0, 100, 600, 400}));
}

CASE("a window in the middle moves with its screen and is only drawn in as far as it sticks out")
{
    CHECK(gives({300, 200, 400, 300}, alone, {}, {1829, 50, 1024, 768}, {}, {2129, 250, 400, 300}));
    CHECK(gives({700, 300, 600, 500}, first, {}, alone, {}, {424, 268, 600, 500}));
    CHECK(gives({300, 100, 1200, 900}, first, {}, alone, {}, {0, 0, 1024, 768}));
    CHECK(gives({-10, 100, 1200, 500}, first, {}, alone, {}, {-176, 100, 1200, 500}));
}

CASE("only panels in the way count")
{
    const Strut half{{0, 712, 500, 56}, BottomEdge};
    CHECK(gives({520, 300, 400, 460}, alone, {}, alone, {half}, {520, 300, 400, 460}));
    CHECK(gives({499.6f, 300, 400, 460}, alone, {}, alone, {half}, {499.6f, 253, 400, 460}));
    CHECK(gives({500.4f, 300, 400, 460}, alone, {}, alone, {half}, {500.4f, 300, 400, 460}));
    const Strut side{{0, 0, 60, 300}, LeftEdge};
    CHECK(gives({0, 100, 400, 460}, alone, {}, alone, {side}, {60, 100, 400, 460}));
    CHECK(gives({0, 300, 400, 460}, alone, {}, alone, {side}, {0, 300, 400, 460}));
}

CASE("a window beyond the screen is fetched until a quarter of the screen shows it")
{
    CHECK(gives({1700, 900, 600, 400}, first, {}, alone, {}, {768, 576, 600, 400}));
    CHECK(gives({-900, 100, 600, 400}, first, {}, alone, {}, {-344, 100, 600, 400}));
    CHECK(gives({100, -900, 600, 400}, first, {}, alone, {}, {100, -144, 600, 400}));
}

CHECK_MAIN
