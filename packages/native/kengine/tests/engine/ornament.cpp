// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "server/ornament.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace kengine;

namespace
{
Ornament from(const std::string &content)
{
    const auto file = std::filesystem::temp_directory_path() / ("kengine-ornament-" + std::to_string(getpid()));
    std::ofstream(file) << content;
    const Ornament result = Ornament::read(Settings::read({file.string()}));
    std::filesystem::remove(file);
    return result;
}

constexpr Rect room{0, 0, 1800, 960};
}

CASE("the settings of the corners are read")
{
    const Ornament ornament = from("[Round-Corners]\nSize=14\nInactiveCornerRadius=10\nOutlineThickness=2\nOutlineColor=255,0,51\nActiveOutlineAlpha=51\n"
                                   "InactiveShadowSize=30\nActiveShadowAlpha=102\nShadowColor=black\nAnimationDuration=100\nExclusions=one,two\n");
    CHECK(ornament.on);
    NEAR(ornament.looks.lit.corner, 14, 0);
    NEAR(ornament.looks.resting.corner, 10, 0);
    NEAR(ornament.looks.lit.line, 2, 0);
    CHECK((ornament.looks.lit.lineColor == Color{1, 0, 0.2f, 0.2f}));
    NEAR(ornament.looks.lit.reach, 60, 0);
    NEAR(ornament.looks.resting.reach, 30, 0);
    CHECK((ornament.looks.lit.shade == Color{0, 0, 0, 0.4f}));
    CHECK((ornament.looks.resting.shade == Color{0, 0, 0, 64.0f / 255}));
    CHECK(ornament.blend == 100000000);
    CHECK((ornament.excluded == std::vector<std::string>{"one", "two"}));
}

CASE("nonsense in the settings keeps the usual look")
{
    const Ornament ornament = from("[Round-Corners]\nSize=-4\nOutlineThickness=wide\nOutlineColor=1,2,900\nActiveOutlineAlpha=256\nShadowSize=1e30\n");
    NEAR(ornament.looks.lit.corner, 12, 0);
    NEAR(ornament.looks.lit.line, 1, 0);
    CHECK((ornament.looks.lit.lineColor == Color{1, 1, 1, 40.0f / 255}));
    NEAR(ornament.looks.lit.reach, 60, 0);
}

CASE("the effect can be switched off")
{
    CHECK(!from("[Plugins]\nkwin4_effect_shapecornersEnabled=false\n").on);
}

CASE("excluded windows are found by program, app and the end of the title")
{
    Ornament ornament;
    ornament.excluded = {"org.kernora.screenshot"};
    CHECK(ornament.suits("dolphin", "org.kde.dolphin", "Home \u2014 Dolphin"));
    CHECK(!ornament.suits("python3", "Org.Kernora.Screenshot", ""));
    CHECK(!ornament.suits("org.kernora.screenshot", "", ""));
    CHECK(!ornament.suits("viewer", "viewer", "picture \u2014 org.kernora.screenshot"));
    CHECK(ornament.suits("viewer", "viewer", "org.kernora.screenshot \u2014 Viewer"));
    CHECK(!ornament.suits("krunner", "krunner", ""));
    CHECK(!ornament.suits("kdp-desk", "kwin", ""));
    CHECK(ornament.suits("krunner-like", "krunner", ""));
}

CASE("windows that fill the screen side by side are in a row")
{
    CHECK((inRows({{0, 0, 900, 960}, {900, 0, 900, 960}}, room) == std::vector{true, true}));
    CHECK((inRows({{0, 0, 900, 960}, {902, 0, 898, 960}}, room) == std::vector{false, false}));
    CHECK((inRows({{0, 0, 600, 400}, {600, 300, 1200, 200}, {1300, 500, 100, 100}}, room) == std::vector{true, true, false}));
    CHECK((inRows({{100, 0, 300, 480}, {900, 480, 300, 480}}, room) == std::vector{true, true}));
    CHECK((inRows({{0, 0, 900, 480}, {0, 480, 900, 480}, {900, 0, 900, 960}}, room) == std::vector{true, true, true}));
}

CASE("equal gaps still make a row and wide ones do not")
{
    CHECK((inRows({{10, 10, 885, 940}, {905, 10, 885, 940}}, room) == std::vector{true, true}));
    CHECK((inRows({{10, 10, 885, 940}, {915, 10, 875, 940}}, room) == std::vector{false, false}));
    CHECK((inRows({{50, 10, 825, 940}, {925, 10, 825, 940}}, room) == std::vector{false, false}));
}

CASE("one window alone is never a row")
{
    CHECK((inRows({{0, 0, 1800, 960}}, room) == std::vector{false}));
    CHECK(inRows({}, room).empty());
    CHECK((inRows({{0, 0, 0, 0}, {0, 0, 0, 0}}, room) == std::vector{false, false}));
}

CASE("a window fills the room within a pixel")
{
    CHECK(fills({0.5f, 0, 1799, 960}, room));
    CHECK(!fills({0, 2, 1800, 960}, room));
    CHECK(!fills({0, 0, 1797, 960}, room));
}

CASE("the program of a process is known by its file")
{
    CHECK(programOf(static_cast<uint32_t>(getpid())) == "test-ornament");
    CHECK(programOf(0).empty());
}

CHECK_MAIN
