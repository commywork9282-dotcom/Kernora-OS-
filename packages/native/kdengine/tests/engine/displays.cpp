// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "displays.h"
#include "json.h"

#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace kdengine;

static const char *stored = R"([
  {"name": "outputs", "data": [
    {"connectorName": "Virtual-1", "edidIdentifier": "RHT 4660 0 42 2014 0", "edidHash": "8c", "mode": {"width": 1920, "height": 1080, "refreshRate": 60000}, "scale": 1.05},
    {"connectorName": "DP-1", "edidIdentifier": "SAM 1 2 3 2020 0", "edidHash": "aa", "mode": {"width": 2560, "height": 1440, "refreshRate": 143912}, "scale": 1.25},
    {"connectorName": "DP-2", "edidIdentifier": "SAM 1 2 3 2020 0", "edidHash": "aa", "mode": {"width": 1920, "height": 1080, "refreshRate": 59940}, "scale": 9},
    {"connectorName": "HDMI-A-1", "edidIdentifier": "", "edidHash": "bb", "scale": 1.5}
  ]},
  {"name": "setups", "data": [
    {"lidClosed": false, "outputs": [{"enabled": true, "outputIndex": 0, "position": {"x": 7, "y": 5}, "priority": 0}]},
    {"lidClosed": false, "outputs": [
      {"enabled": true, "outputIndex": 1, "position": {"x": 0, "y": 0}, "priority": 1},
      {"enabled": true, "outputIndex": 2, "position": {"x": -1920, "y": 100}, "priority": 0},
      {"enabled": false, "outputIndex": 0, "position": {"x": 0, "y": 0}}]},
    {"lidClosed": false, "outputs": [{"enabled": false, "outputIndex": 1, "position": {"x": 1, "y": 1}, "priority": 0}]},
    {"lidClosed": true, "outputs": [{"enabled": true, "outputIndex": 77, "position": {"x": 1, "y": 1}, "priority": 0}]}
  ]}
])";

static const Monitor virtualOne{"Virtual-1", "Red Hat, Inc.", "Virtual-1-QEMU Monitor", "RHT 4660 0 42 2014 0", "8c", "", 480, 270, false};
static const std::vector<Mode> manyModes{{1920, 1080, 74998, true}, {1920, 1080, 60000, false}, {2560, 1440, 143912, false}, {3840, 2160, 30000, false}, {1024, 768, 60004, false}};

CASE("the choice of the user comes first, then the rules")
{
    const Displays displays = Displays::parse(stored);
    CHECK(displays.mode(virtualOne, manyModes) == 1u);
    CHECK(displays.scale(virtualOne, manyModes[1], false) == 1.05f);
    CHECK(Displays().mode(virtualOne, manyModes) == 0u);
    CHECK(Displays().scale(virtualOne, manyModes[0], false) == 1.05f);
    CHECK(displays.mode(virtualOne, std::vector<Mode>{{800, 600, 60000, true}}) == 0u);
    CHECK(!displays.mode(virtualOne, {}));
}

CASE("two monitors of one kind are told apart by the connector")
{
    const Displays displays = Displays::parse(stored);
    Monitor twin{"DP-1", "Samsung", "S27", "SAM 1 2 3 2020 0", "aa", "", 600, 340, false};
    CHECK(displays.scale(twin, manyModes[2], false) == 1.25f);
    CHECK(displays.mode(twin, manyModes) == 2u);
    twin.connector = "DP-2";
    CHECK(displays.scale(twin, manyModes[2], false) == Displays::bestScale(twin, manyModes[2], false));
    twin.connector = "DP-3";
    CHECK(displays.mode(twin, manyModes) == 0u);
    const Monitor nameless{"HDMI-A-1", "", "HDMI-A-1-", "NEW 1 1 1 1 1", "bb", "", 0, 0, false};
    CHECK(displays.scale(nameless, manyModes[0], false) == 1.5f);
    const Monitor blank{"VGA-1", "", "VGA-1-", "", "", "", 0, 0, false};
    CHECK(displays.scale(blank, manyModes[0], false) == 1);
}

CASE("places on the desk")
{
    const Displays displays = Displays::parse(stored);
    const Monitor one{"DP-1", "", "", "SAM 1 2 3 2020 0", "aa", "", 0, 0, false};
    const Monitor two{"DP-2", "", "", "SAM 1 2 3 2020 0", "aa", "", 0, 0, false};
    const auto alone = displays.spots(std::vector{virtualOne}, false);
    CHECK(alone && alone->size() == 1 && alone->front().x == 7 && alone->front().y == 5 && alone->front().enabled);
    const auto three = displays.spots(std::vector{two, virtualOne, one}, false);
    CHECK(three && three->size() == 3);
    if (three && three->size() == 3) {
        CHECK((*three)[0].x == -1920 && (*three)[0].y == 100 && (*three)[0].priority == 0);
        CHECK(!(*three)[1].enabled);
        CHECK((*three)[2].x == 0 && (*three)[2].priority == 1);
    }
    CHECK(!displays.spots(std::vector{two, two, one}, false));
    CHECK(!displays.spots(std::vector{one, two}, false));
    CHECK(!displays.spots(std::vector{one}, false));
    CHECK(!displays.spots(std::vector{virtualOne}, true));
}

CASE("the best mode")
{
    using Modes = std::vector<Mode>;
    CHECK(Displays::bestMode(Modes{{1920, 1080, 60000, true}, {1920, 1080, 144000, false}, {2560, 1440, 60000, false}}) == 1u);
    CHECK(Displays::bestMode(Modes{{3840, 2160, 60000, true}, {5120, 1440, 60000, false}, {5120, 1440, 120000, false}}) == 2u);
    CHECK(Displays::bestMode(Modes{{3840, 2160, 30000, true}, {2560, 1440, 60000, false}, {1920, 1080, 75000, false}}) == 1u);
    CHECK(Displays::bestMode(Modes{{800, 600, 30000, false}, {1024, 768, 24000, false}}) == 1u);
    CHECK(Displays::bestMode(Modes{{1280, 720, 60000, true}, {1920, 1080, 60000, true}}) == 1u);
    CHECK(!Displays::bestMode({}));
}

CASE("the best scale")
{
    const Mode full{1920, 1080, 60000, true};
    const Mode ultra{3840, 2160, 60000, true};
    Monitor monitor;
    CHECK(Displays::bestScale(monitor, ultra, false) == 1);
    monitor.millimetresWide = 600;
    monitor.millimetresHigh = 340;
    CHECK(Displays::bestScale(monitor, full, false) == 1);
    CHECK(Displays::bestScale(monitor, ultra, false) == 1.7f);
    monitor = {.millimetresWide = 290, .millimetresHigh = 170, .internal = true};
    CHECK(Displays::bestScale(monitor, full, true) == 1.3f);
    CHECK(Displays::bestScale(monitor, full, false) == 1.1f);
    monitor = {.millimetresWide = 160, .millimetresHigh = 90, .internal = false};
    CHECK(Displays::bestScale(monitor, full, false) == 1.35f);
    monitor.millimetresHigh = 2;
    CHECK(Displays::bestScale(monitor, full, false) == 1);
}

CASE("a broken file is an empty one")
{
    const std::string text = stored;
    for (size_t cut = 0; cut < text.size(); cut += 7) {
        const Displays displays = Displays::parse(std::string_view(text).substr(0, cut));
        CHECK(!displays.spots(std::vector{virtualOne}, false));
    }
    std::mt19937 random(7);
    for (int round = 0; round < 3000; ++round) {
        std::string damaged = text;
        for (int change = 0; change < 4; ++change) {
            damaged[random() % damaged.size()] = static_cast<char>(random());
        }
        const Displays displays = Displays::parse(damaged);
        const float scale = displays.scale(virtualOne, manyModes[0], false);
        CHECK(scale >= 0.5f && scale <= 5);
        displays.spots(std::vector{virtualOne}, false);
    }
}

CASE("json")
{
    const auto json = Json::parse(R"( {"a": [1, -2.5e2, true, null, "x\n\u0416\ud83d\ude00\"" ], "b": {"c": false}, "a": 3} )");
    CHECK(json.has_value());
    if (json) {
        CHECK((*json)["a"].list().size() == 5);
        CHECK((*json)["a"].list()[1].number() == -250);
        CHECK((*json)["a"].list()[1].whole() == -250);
        CHECK((*json)["a"].list()[2].flag() == true);
        CHECK((*json)["a"].list()[4].text() == "x\nЖ😀\"");
        CHECK((*json)["b"]["c"].flag() == false);
        CHECK(!(*json)["b"]["d"]["e"].number());
        CHECK(!(*json)["b"].whole());
    }
    for (const char *wrong : {"", "{", "[1,]", "{\"a\"}", "{\"a\":1,}", "[1 2]", "1e999", "nan", "+", "\"\\x\"", "\"\\ud800\"", "\"\\u12\"", "\"\n\"", "\"", "[]]", "tru", "{1:2}", "--1"}) {
        CHECK(!Json::parse(wrong));
    }
    CHECK(!Json::parse(std::string(100000, '[')));
    CHECK(Json::parse(std::string(60, '[') + std::string(60, ']')));
    CHECK(!Json(Json::Value(1.5)).whole());
}

CHECK_MAIN
