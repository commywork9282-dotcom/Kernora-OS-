// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "room.h"

#include "server/pulling.h"

namespace
{
const Rect room36{0, 36, 1000, 716};

bool same(const Rect &a, const Rect &b)
{
    const bool equal = std::abs(a.x - b.x) < 0.01f && std::abs(a.y - b.y) < 0.01f && std::abs(a.right() - b.right()) < 0.01f && std::abs(a.bottom() - b.bottom()) < 0.01f;
    if (!equal) {
        std::cerr << a.x << ' ' << a.y << ' ' << a.width << ' ' << a.height << " instead of " << b.x << ' ' << b.y << ' ' << b.width << ' ' << b.height << '\n';
    }
    return equal;
}

struct Pulled : FramedRoom {
    Pulled()
    {
        const WindowId panel = desktop.open(shell, 1, layer(0, 0, 1000, 36), WindowKind::Docked);
        desktop.setDock(panel, {.edges = LeftEdge | RightEdge | TopEdge, .size = {0, 36}, .reserve = 36});
        obey(shell, panel);
        root = layer(0, 0, 300, 200);
        window = framed(owner, root);
        bar(window);
        desktop.setPlace(window, {200, 100});
    }
    void follow()
    {
        const Size size = owner.last("configure").size;
        this->size(root, size.width, size.height);
        obey(owner, window);
    }
    void pull(Point from, Point to)
    {
        point(from.x, from.y);
        press();
        point(to.x, to.y);
        obey(owner, window);
        follow();
    }

    Owner shell;
    Owner owner;
    LayerId root = 0;
    WindowId window = 0;
};
}

CASE("a moved window catches at the edges of the screen, of others and in the middle")
{
    const Surroundings alone{room36, {}};
    const auto move = [](const Snapping &snapping, const Surroundings &around, float x, float y) {
        const Point at = snappedMove(snapping, around, {x, y, 200, 100}, false, false);
        return Rect{at.x, at.y, 0, 0};
    };
    CHECK(same(move({}, alone, 9, 300), {0, 300, 0, 0}) && same(move({}, alone, 10, 300), {10, 300, 0, 0}));
    CHECK(same(move({}, alone, -9, 45), {0, 36, 0, 0}) && same(move({}, alone, 795, 648), {800, 652, 0, 0}));
    const Surroundings beside{room36, {{300, 300, 200, 200}}};
    CHECK(same(move({}, beside, 92, 305), {100, 300, 0, 0}) && same(move({}, beside, 505, 394), {500, 400, 0, 0}));
    CHECK(same(move({}, beside, 92, 200), {100, 200, 0, 0}) && same(move({}, beside, 92, 190), {92, 190, 0, 0}));
    CHECK(same(move({}, {room36, {{-194, 300, 200, 200}}}, 4, 350), {0, 350, 0, 0}));
    CHECK(same(move({}, {room36, {{-203, 300, 200, 200}}}, -4, 350), {-3, 350, 0, 0}));
    CHECK(same(move({.windowZone = 0}, beside, 92, 305), {92, 305, 0, 0}));
    const Snapping overlapping{.onlyOverlapping = true};
    CHECK(same(move(overlapping, beside, 5, 200), {5, 200, 0, 0}) && same(move(overlapping, beside, -5, 200), {0, 200, 0, 0}));
    CHECK(same(move(overlapping, beside, 92, 250), {92, 250, 0, 0}) && same(move(overlapping, beside, 108, 250), {100, 250, 0, 0}));
    const Snapping middle{.middleZone = 40};
    CHECK(same(move(middle, alone, 410, 330), {400, 344, 0, 0}) && same(move(middle, alone, 445, 330), {445, 330, 0, 0}));
    CHECK(same(move(middle, alone, 3, 350), {0, 344, 0, 0}) && same(move(middle, alone, 380, 650), {400, 652, 0, 0}));
    CHECK(same(move({}, alone, 410, 330), {410, 330, 0, 0}));
}

CASE("a pulled edge catches where a moved window does")
{
    const Surroundings beside{room36, {{609, 300, 100, 190}}};
    const auto pull = [](const Surroundings &around, const Rect &window, uint32_t edges, const Snapping &snapping = {}) {
        return snappedPull(snapping, around, window, edges);
    };
    CHECK(same(pull(beside, {400, 300, 200, 200}, RightEdge), {400, 300, 209, 200}));
    CHECK(same(pull(beside, {400, 300, 199, 200}, RightEdge), {400, 300, 199, 200}));
    CHECK(same(pull(beside, {400, 300, 203, 195}, RightEdge | BottomEdge), {400, 300, 209, 190}));
    CHECK(same(pull(beside, {400, 300, 203, 195}, BottomEdge), {400, 300, 203, 195}));
    CHECK(same(pull(beside, {609, 498, 95, 100}, RightEdge), {609, 498, 95, 100}));
    CHECK(same(pull(beside, {609, 490, 95, 100}, RightEdge), {609, 490, 100, 100}));
    CHECK(same(pull(beside, {5, 40, 200, 200}, LeftEdge | TopEdge), {0, 36, 205, 204}));
    CHECK(same(pull(beside, {5, 40, 200, 200}, RightEdge | BottomEdge), {5, 40, 200, 200}));
    CHECK(same(pull({room36, {}}, {5, 40, 200, 200}, LeftEdge | TopEdge, {.onlyOverlapping = true}), {5, 40, 200, 200}));
    CHECK(same(pull({room36, {}}, {-5, 30, 200, 200}, LeftEdge | TopEdge, {.onlyOverlapping = true}), {0, 36, 195, 194}));
}

CASE("a piece of the title bar stays where the pointer can take it")
{
    const Ground ground{{{0, 0, 1000, 800}}, {{0, 0, 1000, 36}, {250, 752, 500, 48}}};
    const auto move = [&](const Ground &on, float x, float y) {
        const std::optional<Point> at = reachableMove(on, {x, y, 200, 300}, 48);
        return at ? Rect{at->x, at->y, 0, 0} : Rect{};
    };
    CHECK(same(move(ground, 100, 10), {100, 36, 0, 0}) && same(move(ground, -150, 100), {-100, 100, 0, 0}) && same(move(ground, 950, 100), {900, 100, 0, 0}));
    CHECK(same(move(ground, 0, 790), {0, 752, 0, 0}) && same(move(ground, 400, 790), {400, 704, 0, 0}));
    const Ground two{{{0, 0, 1000, 800}, {1000, 0, 500, 400}}, {}};
    CHECK(same(move(two, 1200, 600), {1200, 352, 0, 0}) && same(move(two, 950, 600), {900, 600, 0, 0}) && same(move(two, 950, 100), {950, 100, 0, 0}));

    const auto pull = [&](const Rect &window, uint32_t edges) { return reachablePull(ground, window, edges, 48).value_or(Rect{}); };
    CHECK(same(pull({300, 10, 200, 300}, TopEdge), {300, 36, 200, 274}) && same(pull({300, 10, 200, 300}, TopEdge | LeftEdge), {300, 36, 200, 274}));
    CHECK(same(pull({500, 200, 50, 300}, LeftEdge), {450, 200, 100, 300}) && same(pull({500, 200, 50, 300}, RightEdge | BottomEdge), {500, 200, 100, 300}));
    CHECK(same(pull({500, 200, 200, 20}, BottomEdge), {500, 200, 200, 48}) && same(pull({300, 100, 200, 300}, TopEdge | RightEdge), {300, 100, 200, 300}));

    const Borders borders{0, 48, 0, 0};
    CHECK((ground.work() == Rect{0, 36, 1000, 716}));
    CHECK(!astray(ground, {0, 36, 200, 300}, borders, false) && astray(ground, {0, 35, 200, 300}, borders, true));
    CHECK(astray(ground, {-101, 100, 200, 300}, borders, false) && !astray(ground, {-100, 100, 200, 300}, borders, false));
    CHECK(astray(ground, {901, 100, 200, 300}, borders, false) && astray(ground, {100, 705, 200, 300}, borders, false));
}

CASE("the title bar cannot be pulled under a panel")
{
    Pulled room;
    room.pull({350, 97}, {350, 2});
    CHECK(room.at(room.window, 200, 84, 300, 264));
    CHECK(room.desktop.place(room.window)->bottom() == 348);
    room.release();
    room.follow();
    room.point(350, 60);
    room.press();
    CHECK(room.desktop.beginMove(room.framer, room.window, room.framer.last("press").serial));
    room.point(350, 5);
    CHECK(room.desktop.place(room.window)->y == 84);
    room.point(990, 600);
    CHECK(room.desktop.place(room.window)->x == 840);
    room.release();
}

CASE("a window that already lies outside is not pulled in")
{
    Pulled room;
    room.desktop.setPlace(room.window, {950, 100});
    room.pull({946, 250}, {936, 250});
    CHECK(room.at(room.window, 940, 148, 310, 200));
    room.release();
    room.follow();
    room.desktop.setPlace(room.window, {890, 100});
    room.pull({886, 250}, {926, 250});
    CHECK(room.at(room.window, 900, 148, 300, 200));
}

CASE("only windows that can be seen catch others")
{
    Pulled room;
    const WindowId other = room.Room::window(room.owner, room.layer(0, 0, 200, 200), 2);
    room.desktop.setPlace(other, {505, 100});
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    const auto drag = [&](float by) {
        room.desktop.setPlace(room.window, {200, 100});
        room.point(350, 120);
        room.press();
        CHECK(room.desktop.beginMove(room.framer, room.window, room.framer.last("press").serial));
        room.point(350 + by, 160);
        const float x = room.desktop.place(room.window)->x;
        room.release();
        return x;
    };
    CHECK(drag(1) == 205);
    room.desktop.setWindowDesktops(other, {"two"});
    CHECK(drag(1) == 201);
}

CASE("the pointer needs a push to get to the other screen")
{
    Room room;
    room.desktop.addScreen({2, {1000, 0, 800, 600}, 1, 60000});
    const auto go = [&](float dx, float dy = 0) {
        room.desktop.pointerMoved(room.now, dx, dy);
        const Point at = room.desktop.pointer();
        return Point{std::round(at.x * 100) / 100, std::round(at.y * 100) / 100};
    };
    const auto start = [&](float x, float y, const Manners &manners) {
        room.desktop.setManners({.crossing = 0, .cornersHold = false});
        room.point(x, y);
        room.desktop.setManners(manners);
    };
    start(900, 300, {});
    CHECK((go(90) == Point{990, 300}) && (go(50) == Point{999, 300}) && (go(50) == Point{999, 300}));
    CHECK((go(30) == Point{1020, 300}) && (go(100) == Point{1120, 300}));
    CHECK((go(-200) == Point{1000, 300}) && (go(10) == Point{1010, 300}) && (go(-90) == Point{1000, 300}) && (go(-30) == Point{990, 300}));
    start(900, 20, {});
    CHECK((go(250) == Point{999, 20}) && go(100).x > 1000);
    start(900, 5, {});
    CHECK((go(1500) == Point{999, 5}) && (go(500) == Point{999, 5}));
    start(900, 5, {.cornersHold = false});
    CHECK(go(500).x > 1000);
    start(900, 300, {.crossing = 0});
    CHECK((go(130) == Point{1030, 300}));
    start(900, 700, {.crossing = 0, .cornersHold = false});
    CHECK((go(150) == Point{999, 700}));
}

CASE("the next window with the keys is on the same screen")
{
    for (const bool apart : {true, false}) {
        Room room;
        room.desktop.addScreen({2, {1000, 0, 800, 600}, 1, 60000});
        room.desktop.setManners({.screensApart = apart});
        Owner owner;
        const auto put = [&](uint32_t object, Point at) {
            const WindowId id = room.window(owner, room.layer(0, 0, 200, 200), object);
            room.desktop.setPlace(id, at);
            return id;
        };
        const WindowId first = put(1, {100, 100});
        const WindowId away = put(2, {1100, 100});
        const WindowId second = put(3, {400, 100});
        const WindowId last = put(4, {600, 300});
        for (const WindowId id : {first, second, away, last}) {
            room.desktop.activate(id);
        }
        room.desktop.closeWindow(last);
        CHECK(room.desktop.focused() == (apart ? second : away));
        room.desktop.activate(second);
        room.desktop.setState(second, Minimised, true);
        CHECK(room.desktop.focused() == (apart ? first : away));
    }
}

CASE("a closed dialog gives the keys to its window and brings it up")
{
    Room room;
    Watched watcher;
    room.desktop.watch(watcher);
    Owner owner;
    const WindowId main = room.window(owner, room.layer(0, 0, 400, 300), 1);
    const WindowId dialog = room.window(owner, room.layer(0, 0, 200, 100), 2);
    room.desktop.setParent(dialog, main);
    const WindowId other = room.window(owner, room.layer(0, 0, 400, 300), 3);
    room.desktop.activate(other);
    room.desktop.activate(dialog);
    room.desktop.setState(other, Minimised, false);
    room.desktop.shortcutWindowCommand(other, 1);
    room.desktop.closeWindow(dialog);
    room.desktop.publish();
    CHECK(room.desktop.focused() == main && watcher.stack.back() == main);
    room.desktop.unwatch(watcher);
}

CHECK_MAIN

CASE("a pulled size is counted in whole pixels of the screen, title bar included")
{
    constexpr float scale = 1.05f;
    const auto asked = [](float from, float to) {
        Pulled room;
        room.desktop.addScreen({.name = 1, .area = {0, 0, 1829, 1029}, .scale = scale, .whole = {1920 / scale, 1080 / scale}});
        room.desktop.setRect(room.window, {500, 200, 700, 500});
        room.follow();
        room.pull({850, from}, {850, to});
        return room.owner.last("configure").size.height;
    };
    CHECK(std::abs(asked(199.5f, 100.2f) - (630 / scale - 48)) < 0.01f);
    CHECK(std::abs(asked(199.5f, 10) - (698 / scale - 48)) < 0.01f);
}

CASE("pulling a side does not wear off the other one")
{
    constexpr float scale = 1.05f;
    for (const float high : {300.f, 301.f, 305.f, 309.f, 310.f, 311.f, 317.f}) {
        Pulled room;
        room.desktop.addScreen({.name = 1, .area = {0, 0, 1829, 1029}, .scale = scale, .whole = {1920 / scale, 1080 / scale}});
        room.desktop.setRect(room.window, {500, 200, 700, high + 48});
        room.size(room.root, 700, high);
        room.obey(room.owner, room.window);
        for (int i = 0; i < 3; ++i) {
            room.pull({1202.f + 20 * i, 300}, {1222.f + 20 * i, 300});
            CHECK(std::lround(room.owner.last("configure").size.height) == std::lround(high));
            room.size(room.root, std::round(room.owner.last("configure").size.width), high);
            room.obey(room.owner, room.window);
            room.release();
            room.obey(room.owner, room.window);
        }
        CHECK(room.desktop.place(room.window)->width > 750);
    }
}
