// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "displays.h"
#include "json.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace kengine;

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

CASE("the turn is the one that was chosen, else the way the panel is built in")
{
    const auto chosen = [](const char *turn) {
        return Displays::parse(std::string(R"([{"name":"outputs","data":[{"connectorName":"DSI-1")") + turn + "}]}]");
    };
    Monitor built{.connector = "DSI-1"};
    CHECK(Displays().turn(built) == Turn::None);
    built.standing = Turn::ThreeQuarters;
    CHECK(Displays().turn(built) == Turn::ThreeQuarters);
    CHECK(chosen("").turn(built) == Turn::ThreeQuarters);
    CHECK(chosen(R"(,"transform":"sideways")").turn(built) == Turn::ThreeQuarters);
    CHECK(chosen(R"(,"transform":"Normal")").turn(built) == Turn::None);
    CHECK(chosen(R"(,"transform":"Rotated90")").turn(built) == Turn::Quarter);
    CHECK(chosen(R"(,"transform":"Flipped180")").turn(built) == Turn::MirroredHalf);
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

static const char *kwinExample = R"([
    {
        "data": [
            {
                "brightness": 0.9,
                "connectorName": "Virtual-1",
                "edidIdentifier": "RHT 4660 0 42 2014 0",
                "highDynamicRange": false,
                "iccProfilePath": "",
                "mode": {
                    "height": 1080,
                    "refreshRate": 60000,
                    "width": 1920
                },
                "scale": 1.05
            }
        ],
        "name": "outputs"
    },
    {
        "data": [
            {
                "lidClosed": false,
                "outputs": [
                    {
                        "enabled": true,
                        "outputIndex": 0,
                        "position": {
                            "x": 0,
                            "y": 0
                        },
                        "priority": 0
                    }
                ]
            }
        ],
        "name": "setups"
    }
]
)";

CASE("dump keeps the screen file exactly")
{
    const auto json = Json::parse(kwinExample);
    CHECK(json.has_value());
    if (json) {
        CHECK(strcmp(json->dump().c_str(), kwinExample) == 0);
    }
    CHECK(Json().dump() == "null\n");
    CHECK(Json(Json::Value(true)).dump() == "true\n");
    CHECK(Json(Json::Value(-0.0)).dump() == "0\n");
    CHECK(Json(Json::Value(-5.0)).dump() == "-5\n");
    CHECK(Json(Json::Value(60000.0)).dump() == "60000\n");
    CHECK(Json(Json::Value(std::numeric_limits<double>::infinity())).dump() == "null\n");
    CHECK(strcmp(Json(Json::List{}).dump().c_str(), "[\n]\n") == 0);
    CHECK(strcmp(Json(Json::Members{}).dump().c_str(), "{\n}\n") == 0);
    CHECK(Json(Json::Value("a\b\f\n\r\t\"\\\x01\x1f\xc2\xa0")).dump() == "\"a\\b\\f\\n\\r\\t\\\"\\\\\\u0001\\u001f\u00a0\"\n");
    Json object;
    object["b"] = Json(Json::Value(1.0));
    object["a"] = Json(Json::Value(2.5));
    CHECK(object.dump() == std::string("{\n    \"a\": 2.5,\n    \"b\": 1\n}\n"));
    Json list;
    list.items().push_back(Json(Json::Value(1.0)));
    list.items().push_back(Json(Json::Value("x")));
    list["k"] = Json(Json::Value(true));
    CHECK(list.dump() == std::string("{\n    \"k\": true\n}\n"));
}

CASE("random json survives dump and parse")
{
    std::mt19937 random(19);
    const auto make = [&](auto self, int depth) -> Json {
        const int kind = static_cast<int>(random() % (depth < 4 ? 7 : 4));
        switch (kind) {
        case 0:
            return Json();
        case 1:
            return Json(Json::Value(random() % 2 == 0));
        case 2: {
            const int pick = static_cast<int>(random() % 4);
            if (pick == 0) {
                return Json(Json::Value(static_cast<double>(static_cast<int>(random() % 2000000) - 1000000)));
            }
            if (pick == 1) {
                double value = 0;
                std::uniform_int_distribution<uint64_t> bits(0, std::numeric_limits<uint64_t>::max());
                do {
                    const uint64_t raw = bits(random);
                    std::memcpy(&value, &raw, sizeof(value));
                } while (!std::isfinite(value));
                return Json(Json::Value(value));
            }
            return Json(Json::Value(std::uniform_real_distribution<double>(-100, 100)(random)));
        }
        case 3: {
            std::string text;
            const size_t size = random() % 8;
            for (size_t i = 0; i < size; ++i) {
                const int pick = static_cast<int>(random() % 6);
                text.push_back(static_cast<char>(pick == 0 ? random() % 0x20 : pick == 1 ? '"' : pick == 2 ? '\\' : pick < 4 ? random() % 0x7f : 0x80 + random() % 0x60));
            }
            return Json(Json::Value(std::move(text)));
        }
        case 4:
            return Json(Json::Value(std::string(1, static_cast<char>('a' + random() % 6))));
        case 5: {
            Json::List items;
            const size_t size = random() % 4;
            for (size_t i = 0; i < size; ++i) {
                items.push_back(self(self, depth + 1));
            }
            return Json(std::move(items));
        }
        default: {
            Json::Members members;
            const size_t size = random() % 4;
            for (size_t i = 0; i < size; ++i) {
                members.emplace_back(std::string(1, static_cast<char>('a' + random() % 6)), self(self, depth + 1));
            }
            return Json(std::move(members));
        }
        }
    };
    for (int round = 0; round < 2000; ++round) {
        const Json value = make(make, 0);
        const std::string text = value.dump();
        if (const std::optional<Json> back = Json::parse(text)) {
            CHECK(back->dump() == text);
        } else {
            CHECK(false);
        }
    }
}

CASE("a change goes into the file")
{
    auto example = Json::parse(kwinExample);
    CHECK(example.has_value());
    if (!example) {
        return;
    }
    const Wish wish{virtualOne, {0, 0, 0, true}, {{"scale", Json(Json::Value(1.25))}, {"brightness", Json(Json::Value(0.5))}}};
    const std::string result = Displays::changed(kwinExample, std::span<const Wish>(&wish, 1), false);
    std::string wanted = kwinExample;
    wanted.replace(wanted.find("\"brightness\": 0.9"), 17, "\"brightness\": 0.5");
    wanted.replace(wanted.find("\"scale\": 1.05"), 13, "\"scale\": 1.25");
    CHECK(result == std::string(wanted));
    const Wish plain{virtualOne, {10, 20, 3, true}, {}};
    const std::string moved = Displays::changed(kwinExample, std::span<const Wish>(&plain, 1), false);
    CHECK(moved != kwinExample);
    Json::parse(moved);
    const std::string empty = Displays::changed("", std::span<const Wish>(&plain, 1), false);
    Json::parse(empty);
    const auto value = Json::parse(empty);
    CHECK(value.has_value());
    if (value) {
        CHECK(value->list().size() == 2);
        CHECK(value->list()[0]["name"].text() == "outputs");
        CHECK(value->list()[1]["name"].text() == "setups");
    }
    const std::string broken = Displays::changed("not json", std::span<const Wish>(&plain, 1), true);
    CHECK(broken != "not json");
    const Displays read = Displays::parse(empty);
    const auto spots = read.spots(std::vector{virtualOne}, false);
    CHECK(spots && spots->size() == 1 && spots->front().x == 10 && spots->front().y == 20 && spots->front().priority == 3 && spots->front().enabled);
    CHECK(!read.spots(std::vector{virtualOne}, true));
}

CASE("two equal monitors and a new monitor")
{
    const Monitor first{"DP-1", "", "", "SAM 1 2 3 2020 0", "aa", "", 0, 0, false};
    const Monitor second{"DP-2", "", "", "SAM 1 2 3 2020 0", "aa", "", 0, 0, false};
    const Monitor third{"HDMI-A-1", "", "", "NEW 1 1 1 1 1", "cc", "", 0, 0, false};
    const std::vector<Wish> both{
        {first, {0, 0, 1, true}, {{"scale", Json(Json::Value(1.25))}}},
        {second, {1920, 0, 0, true}, {{"scale", Json(Json::Value(1.5))}}},
    };
    const std::string result = Displays::changed(stored, both, false);
    const Displays displays = Displays::parse(result);
    CHECK(displays.scale(first, manyModes[2], false) == 1.25f);
    CHECK(displays.scale(second, manyModes[2], false) == 1.5f);
    const auto spots = displays.spots(std::vector{first, second}, false);
    CHECK(spots && spots->size() == 2 && (*spots)[0].x == 0 && (*spots)[1].x == 1920 && (*spots)[1].priority == 0);
    const std::string withTwo = Displays::changed(stored, both, false);
    const Displays after = Displays::parse(withTwo);
    const Displays before = Displays::parse(stored);
    CHECK(after.scale(first, manyModes[2], false) == 1.25f);
    CHECK(after.scale(second, manyModes[2], false) == 1.5f);
    const auto two = after.spots(std::vector{first, second}, false);
    CHECK(two && two->size() == 2 && (*two)[0].x == 0 && (*two)[1].x == 1920 && (*two)[1].priority == 0);
    const Wish fresh{third, {0, 1080, 2, true}, {{"scale", Json(Json::Value(1.75))}}};
    const std::string pairText = Displays::changed(stored, std::span<const Wish>(&fresh, 1), false);
    const Displays pairDoc = Displays::parse(pairText);
    CHECK(pairDoc.scale(first, manyModes[2], false) == 1.25f);
    CHECK(pairDoc.scale(third, manyModes[0], false) == 1.75f);
    const auto one = pairDoc.spots(std::vector{virtualOne}, false);
    CHECK(one && one->size() == 1 && (*one)[0].x == 7);
    const Wish againFirst{first, {5, 6, 1, true}, {{"scale", Json(Json::Value(1.1))}}};
    const std::string twoMonitors = Displays::changed(stored, std::vector<Wish>{againFirst, fresh}, false);
    const Displays joined = Displays::parse(twoMonitors);
    const auto bothSpots = joined.spots(std::vector{first, third}, false);
    CHECK(bothSpots && bothSpots->size() == 2 && (*bothSpots)[0].x == 5 && (*bothSpots)[1].y == 1080 && (*bothSpots)[1].priority == 2);
    CHECK(joined.spots(std::vector{virtualOne}, false) && joined.spots(std::vector{virtualOne}, false)->front().x == 7);
    const Wish aloneThird{third, {0, 1080, 2, true}, {}};
    const std::string closedText = Displays::changed(stored, std::span<const Wish>(&aloneThird, 1), true);
    const Displays closedDoc = Displays::parse(closedText);
    CHECK(!closedDoc.spots(std::vector{third}, false));
    const auto closedSpots = closedDoc.spots(std::vector{third}, true);
    CHECK(closedSpots && closedSpots->size() == 1 && (*closedSpots)[0].x == 0 && (*closedSpots)[0].y == 1080);
    CHECK(before.scale(first, manyModes[2], false) == 1.25f);
}

CASE("all disabled returns the text")
{
    const std::vector<Wish> off{{virtualOne, {0, 0, 0, false}, {}}};
    CHECK(Displays::changed("text", off, false) == "text");
    CHECK(Displays::changed(stored, off, false) == stored);
    const Wish on{"DP-1", "", "", "SAM 1 2 3 2020 0", "aa", "", 0, 0, false};
    CHECK(Displays::changed(stored, off, false) == stored);
    const std::vector<Wish> mixed{off.front(), on};
    CHECK(Displays::changed(stored, mixed, false) != stored);
}

CASE("random broken texts never crash changed")
{
    std::mt19937 random(9);
    const std::string text = stored;
    for (int round = 0; round < 2000; ++round) {
        std::string damaged = text;
        for (int change = 0; change < 4; ++change) {
            damaged[random() % damaged.size()] = static_cast<char>(random());
        }
        const Wish wish{virtualOne, {1, 2, 3, true}, {{"scale", Json(Json::Value(1.25))}}};
        const std::string result = Displays::changed(damaged, std::span<const Wish>(&wish, 1), random() % 2 == 0);
        (void)Displays::parse(result);
        Json::parse(result);
    }
}

CHECK_MAIN
