// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "room.h"

#include <array>

#include <linux/input-event-codes.h>

CASE("a window appears after its first answer and its first commit")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.desktop.open(owner, 5, root, WindowKind::Normal);
    CHECK(owner.list() == "configure");
    CHECK(owner.told.front().size.width == 0 && owner.told.front().target == 5);
    room.desktop.committed(owner);
    CHECK(!room.desktop.place(window));
    CHECK(!room.desktop.acknowledge(window, 0));
    CHECK(!room.desktop.acknowledge(window, owner.told.front().serial + 1));
    CHECK(room.desktop.acknowledge(window, owner.told.front().serial));
    CHECK(!room.desktop.place(window));
    room.desktop.committed(owner);
    CHECK(room.at(window, 300, 250, 400, 300));
    CHECK(room.desktop.focused() == window);
    CHECK(owner.last("focus").target == 5);
    CHECK(owner.last("configure").states == Focused);
    CHECK(owner.last("enter").target == root);
    NEAR(owner.last("enter").at.x, 199, 0.01);
}

CASE("a click raises and focuses the window below it")
{
    Room room;
    Owner one;
    Owner two;
    const WindowId first = room.window(one, room.layer(0, 0, 600, 600));
    const WindowId second = room.window(two, room.layer(0, 0, 300, 300));
    CHECK(room.desktop.focused() == second);
    one.told.clear();
    two.told.clear();
    room.point(499, 399);
    CHECK(two.last("enter").what == "enter" || two.told.empty());
    room.point(250, 150);
    CHECK(one.count("enter") == 1 && two.count("leave") == 1);
    room.press();
    CHECK(room.desktop.focused() == first);
    CHECK(two.count("blur") == 1 && one.count("focus") == 1);
    CHECK(one.told.back().what == "press");
    room.release();
    room.point(500, 400);
    CHECK(one.last("motion").at.x == 300);
    CHECK(two.count("enter") == 0);
}

CASE("the left button gives the keys at once and raises when it is let go, the others only give the keys")
{
    constexpr uint32_t rightButton = 0x111;
    constexpr uint32_t middleButton = 0x112;
    Room room;
    Watched watcher;
    room.desktop.watch(watcher);
    Owner owner;
    const WindowId below = room.window(owner, room.layer(0, 0, 600, 400), 1);
    const WindowId above = room.window(owner, room.layer(0, 0, 200, 200), 2);
    room.desktop.setPlace(below, {0, 0});
    room.desktop.setPlace(above, {300, 0});
    const auto button = [&](uint32_t code, bool pressed) { room.desktop.pointerButton(room.now, code, pressed); };
    const auto front = [&] {
        room.desktop.publish();
        return watcher.stack.back();
    };
    const auto start = [&] {
        room.desktop.activate(above);
        CHECK(front() == above);
        room.point(50, 50);
    };
    for (const uint32_t code : {rightButton, middleButton}) {
        start();
        button(code, true);
        button(code, false);
        CHECK(room.desktop.focused() == below);
        CHECK(front() == above);
        button(code, true);
        CHECK(front() == below);
        button(code, false);
    }
    start();
    room.press();
    CHECK(room.desktop.focused() == below);
    CHECK(front() == above);
    room.release();
    CHECK(front() == below);

    start();
    room.press();
    room.point(700, 700);
    room.release();
    CHECK(room.desktop.focused() == below);
    CHECK(front() == above);

    start();
    room.desktop.touchDown(room.now, 0, 0.05f, 0.05f);
    CHECK(room.desktop.focused() == below);
    CHECK(front() == above);
    room.desktop.touchDown(room.now, 1, 0.35f, 0.05f);
    CHECK(room.desktop.focused() == below);
    room.desktop.touchUp(room.now, 1);
    CHECK(front() == above);
    room.desktop.touchUp(room.now, 0);
    CHECK(front() == below);
}

CASE("the pointer enters the topmost layer and the place is inside that layer")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 400);
    const LayerId button = room.layer(50, 60, 100, 40, root);
    room.window(owner, root);
    owner.told.clear();
    room.point(310, 210);
    CHECK(owner.told.back().what == "motion");
    room.point(360, 270);
    CHECK(owner.list() == "motion, leave, enter");
    CHECK(owner.last("enter").target == button);
    NEAR(owner.last("enter").at.x, 10, 0.01);
    NEAR(owner.last("enter").at.y, 10, 0.01);
}

CASE("a pressed button keeps the pointer in its layer")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    room.window(owner, root);
    room.point(500, 400);
    owner.told.clear();
    room.press();
    room.point(10, 20);
    CHECK(owner.list() == "press, motion");
    NEAR(owner.last("motion").at.x, 10 - 400, 0.01);
    room.release();
    CHECK(owner.list() == "press, motion, release, leave");
}

CASE("a window follows the pointer after begin_move")
{
    Room room;
    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 200, 200));
    room.point(500, 400);
    CHECK(!room.desktop.beginMove(window, 12345));
    room.press();
    const uint32_t serial = owner.last("press").serial;
    CHECK(!room.desktop.beginMove(window, serial + 1));
    owner.told.clear();
    CHECK(room.desktop.beginMove(window, serial));
    CHECK(owner.list() == "leave");
    room.point(530, 380);
    CHECK(room.at(window, 430, 280, 200, 200));
    room.release();
    CHECK(owner.list() == "leave, enter");
    CHECK(!room.desktop.beginMove(window, serial));
    room.point(540, 380);
    CHECK(room.at(window, 430, 280, 200, 200));
}

CASE("pulling the left edge keeps the right edge in place")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    const WindowId window = room.window(owner, root);
    room.desktop.setLimits(window, {100, 100}, {260, 0});
    room.point(405, 400);
    room.press();
    CHECK(room.desktop.beginResize(window, owner.last("press").serial, LeftEdge));
    CHECK(owner.last("configure").states == (Focused | Resizing));
    room.obey(owner, window);
    room.point(385, 400);
    CHECK(owner.last("configure").size.width == 220);
    CHECK(room.at(window, 400, 300, 200, 200));
    room.size(root, 220, 200);
    room.obey(owner, window);
    CHECK(room.at(window, 380, 300, 220, 200));

    owner.told.clear();
    room.point(300, 400);
    room.point(290, 400);
    room.point(280, 400);
    CHECK(owner.count("configure") == 1);
    CHECK(owner.last("configure").size.width == 260);
    room.point(450, 400);
    room.size(root, 260, 200);
    room.obey(owner, window);
    CHECK(room.at(window, 340, 300, 260, 200));
    CHECK(owner.last("configure").size.width == 155);
    room.release();
    CHECK(!(owner.last("configure").states & Resizing));
    CHECK(owner.last("configure").size.width == 155);
    room.size(root, 155, 200);
    room.obey(owner, window);
    CHECK(room.at(window, 445, 300, 155, 200));
}

CASE("maximise fills the screen and restore brings the old place back")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    const WindowId window = room.window(owner, root);
    room.desktop.setState(window, Maximised, true);
    CHECK(owner.last("configure").size.width == 1000 && owner.last("configure").size.height == 800);
    CHECK(room.at(window, 400, 300, 200, 200));
    room.size(root, 1000, 800);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 0, 1000, 800));
    room.desktop.setState(window, FullScreen, true);
    CHECK(owner.last("configure").states == (Focused | Maximised | FullScreen));
    room.obey(owner, window);
    room.desktop.setState(window, FullScreen, false);
    CHECK(owner.last("configure").size.width == 1000);
    room.obey(owner, window);
    room.desktop.setState(window, Maximised, false);
    CHECK(owner.last("configure").size.width == 200);
    room.size(root, 200, 200);
    room.obey(owner, window);
    CHECK(room.at(window, 400, 300, 200, 200));
}

CASE("a minimised window hides, gives the focus on and comes back")
{
    Room room;
    Owner one;
    Owner two;
    const WindowId first = room.window(one, room.layer(0, 0, 200, 200));
    const WindowId second = room.window(two, room.layer(0, 0, 300, 300));
    room.desktop.setState(second, Minimised, true);
    CHECK(!room.desktop.place(second));
    CHECK(room.desktop.focused() == first);
    CHECK(two.last("configure").states == Minimised);
    room.desktop.committed(two);
    CHECK(!room.desktop.place(second));
    room.desktop.setState(second, Minimised, false);
    CHECK(room.at(second, 420, 316, 300, 300));
    CHECK(room.desktop.focused() == first && two.last("configure").states == 0);
    room.desktop.setState(second, Minimised, true);
    CHECK(!room.desktop.place(second));
    room.desktop.activate(second);
    CHECK(room.at(second, 420, 316, 300, 300));
    CHECK(room.desktop.focused() == second);
    CHECK(two.last("configure").states == Focused);
}

CASE("dialogs are minimised and restored with their window, and a modal one takes the window along")
{
    Room room;
    Watched watch;
    room.desktop.watch(watch);
    Owner owner;
    const auto open = [&](uint32_t object, WindowId parent, uint32_t traits) {
        const WindowId id = room.desktop.open(owner, object, room.layer(0, 0, 200, 200), WindowKind::Normal);
        room.desktop.setParent(id, parent);
        room.desktop.setManner(id, parent ? WindowType::Dialog : WindowType::Normal, traits);
        room.obey(owner, id);
        return id;
    };
    const WindowId other = open(1, 0, 0);
    const WindowId main = open(2, 0, 0);
    const WindowId tool = open(3, main, 0);
    const WindowId deep = open(4, tool, 0);
    const WindowId modal = open(5, main, Modal);
    const auto down = [&] {
        room.desktop.publish();
        std::vector<WindowId> all;
        for (const auto &[id, info] : watch.known) {
            if (info.states & Minimised) {
                all.push_back(id);
            }
        }
        return all;
    };
    using Windows = std::vector<WindowId>;
    CHECK(down().empty() && room.desktop.focused() == modal);
    room.desktop.setState(main, Minimised, true);
    CHECK((down() == Windows{main, tool, deep}) && room.desktop.focused() == modal);
    room.desktop.setState(main, Minimised, false);
    CHECK(down().empty() && room.desktop.focused() == modal);
    room.desktop.setState(modal, Minimised, true);
    CHECK((down() == Windows{main, tool, deep, modal}) && room.desktop.focused() == other);
    room.desktop.setState(tool, Minimised, false);
    CHECK((down() == Windows{main, modal}) && room.desktop.focused() == other);
    room.desktop.activate(main);
    CHECK(down().empty() && room.desktop.focused() == modal);
    room.desktop.unwatch(watch);
}

CASE("a click outside closes menus and does not go through")
{
    Room room;
    Owner owner;
    Owner other;
    const WindowId behind = room.window(other, room.layer(0, 0, 900, 700), 9);
    const WindowId window = room.window(owner, room.layer(0, 0, 400, 400), 1);
    const LayerId menuLayer = room.layer(0, 0, 150, 200);
    const WindowId menu = room.desktop.open(owner, 2, menuLayer, WindowKind::Popup);
    room.desktop.committed(owner);
    CHECK(!room.desktop.place(menu));
    CHECK(room.desktop.setPopup(menu, window, {{30, 40, 0, 0}, 0, RightEdge | BottomEdge, {}, 0, {150, 200}}, true));
    CHECK(owner.last("placed").at.x == 30 && owner.last("placed").at.y == 40);
    CHECK(owner.last("configure").target == 2 && owner.last("configure").size.width == 150);
    room.obey(owner, menu);
    CHECK(room.at(menu, 330, 240, 150, 200));
    CHECK(room.desktop.focused() == menu);
    CHECK(owner.last("focus").target == 2);
    const LayerId deeperLayer = room.layer(0, 0, 100, 100);
    const WindowId deeper = room.desktop.open(owner, 3, deeperLayer, WindowKind::Popup);
    CHECK(!room.desktop.setPopup(deeper, deeper, {}, true));
    CHECK(room.desktop.setPopup(deeper, menu, {{150, 10, 0, 0}, 0, RightEdge | BottomEdge, {}, 0, {}}, true));
    room.obey(owner, deeper);
    CHECK(room.at(deeper, 480, 250, 100, 100));

    room.point(340, 400);
    owner.told.clear();
    room.press();
    CHECK(!room.desktop.place(deeper));
    CHECK(room.desktop.place(menu));
    CHECK(owner.count("close") == 1 && owner.last("close").target == 3);
    CHECK(owner.count("press") == 1);
    room.release();

    room.point(100, 100);
    owner.told.clear();
    other.told.clear();
    room.press();
    room.release();
    CHECK(!room.desktop.place(menu));
    CHECK(owner.last("close").target == 2);
    CHECK(other.count("press") == 0);
    CHECK(room.desktop.focused() == window);
    room.press();
    CHECK(room.desktop.focused() == behind);
}

CASE("a menu near the edge of the screen turns to the other side")
{
    Room room;
    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 1000, 800));
    const WindowId menu = room.desktop.open(owner, 2, room.layer(0, 0, 200, 300), WindowKind::Popup);
    const Placement below{{900, 700, 80, 30}, LeftEdge | BottomEdge, RightEdge | BottomEdge, {0, 4}, FlipY | SlideX, {200, 300}};
    CHECK(room.desktop.setPopup(menu, window, below, true));
    room.obey(owner, menu);
    CHECK(room.at(menu, 800, 396, 200, 300));
    Placement again = below;
    again.beside = {100, 100, 80, 30};
    CHECK(room.desktop.setPopup(menu, window, again, true));
    CHECK(room.at(menu, 100, 134, 200, 300));
    CHECK(owner.last("placed").at.y == 134);
}

CASE("a menu keeps to the screen where the middle of its window is")
{
    Room room;
    Owner owner;
    room.desktop.addScreen({2, {1000, 0, 1200, 900}, 1, 60000});
    const WindowId window = room.window(owner, room.layer(0, 0, 600, 400));
    room.desktop.setPlace(window, {800, 100});
    const WindowId menu = room.desktop.open(owner, 2, room.layer(0, 0, 200, 300), WindowKind::Popup);
    const Placement right{{50, 20, 10, 10}, RightEdge | BottomEdge, RightEdge | BottomEdge, {0, 0}, SlideX | SlideY, {200, 300}};
    CHECK(room.desktop.setPopup(menu, window, right, true));
    room.obey(owner, menu);
    CHECK(room.at(menu, 1000, 130, 200, 300));
    room.desktop.setPlace(window, {600, 100});
    CHECK(room.desktop.setPopup(menu, window, right, true));
    CHECK(room.at(menu, 660, 130, 200, 300));
    Placement far = right;
    far.beside = {500, 20, 10, 10};
    CHECK(room.desktop.setPopup(menu, window, far, true));
    CHECK(room.at(menu, 800, 130, 200, 300));
}

CASE("popups are placed like the rules say")
{
    const Rect room{0, 0, 1000, 800};
    const auto place = [&](Rect beside, uint32_t anchor, uint32_t gravity, uint32_t adjust, Size size, Point offset = {}) {
        return placePopup({beside, anchor, gravity, offset, adjust, size}, room);
    };
    const auto same = [](const Rect &a, const Rect &b) {
        const bool equal = a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
        if (!equal) {
            std::cerr << "placed at " << a.x << ' ' << a.y << ' ' << a.width << ' ' << a.height << '\n';
        }
        return equal;
    };
    CHECK(same(place({100, 100, 40, 20}, 0, 0, 0, {60, 60}), {90, 80, 60, 60}));
    CHECK(same(place({100, 100, 40, 20}, RightEdge, RightEdge, 0, {60, 60}), {140, 80, 60, 60}));
    CHECK(same(place({100, 100, 40, 20}, LeftEdge | TopEdge, LeftEdge | TopEdge, 0, {60, 60}, {-3, 5}), {37, 45, 60, 60}));
    CHECK(same(place({970, 100, 20, 20}, RightEdge | TopEdge, RightEdge | BottomEdge, 0, {60, 60}), {990, 100, 60, 60}));
    CHECK(same(place({970, 100, 20, 20}, RightEdge | TopEdge, RightEdge | BottomEdge, FlipX, {60, 60}, {5, 0}), {905, 100, 60, 60}));
    CHECK(same(place({970, 100, 20, 20}, RightEdge | TopEdge, RightEdge | BottomEdge, SlideX, {60, 60}), {940, 100, 60, 60}));
    CHECK(same(place({30, 100, 960, 20}, RightEdge, RightEdge, FlipX | SlideX, {60, 60}), {940, 80, 60, 60}));
    CHECK(same(place({10, 700, 20, 20}, BottomEdge | LeftEdge, BottomEdge | RightEdge, ResizeY, {60, 200}), {10, 720, 60, 80}));
    CHECK(same(place({10, 700, 20, 20}, BottomEdge | LeftEdge, BottomEdge | RightEdge, SlideY | ResizeY, {60, 2000}), {10, 0, 60, 800}));
    CHECK(same(place({-50, 100, 20, 20}, LeftEdge, LeftEdge, SlideX, {60, 60}), {0, 80, 60, 60}));
    CHECK(same(place({-500, -500, 20, 20}, 0, 0, ResizeX | ResizeY, {60, 60}), {0, 0, 1, 1}));
}

CASE("an input area takes the pointer where nothing is drawn and leaves it where it is empty")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    const LayerId shadow = room.layer(-50, -50, 300, 300, root);
    room.window(owner, root);
    room.desktop.scene().apply({SetInput{shadow, Rect{50, 50, 200, 200}}}, room.now);
    room.point(380, 280);
    CHECK(owner.last("leave").target == shadow || owner.count("enter") == owner.count("leave"));
    room.point(410, 310);
    CHECK(owner.last("enter").target == shadow && owner.last("enter").at.x == 60);
    room.desktop.scene().apply({SetInput{shadow, Rect{}}}, room.now);
    room.point(411, 310);
    CHECK(owner.last("enter").target == root);
    room.desktop.scene().apply({SetInput{shadow, std::nullopt}}, room.now);
    room.point(380, 280);
    CHECK(owner.last("enter").target == shadow);
}

CASE("a client that is gone takes its windows along and hears nothing")
{
    Room room;
    Owner one;
    Owner two;
    const WindowId first = room.window(one, room.layer(0, 0, 500, 500));
    const WindowId second = room.window(two, room.layer(0, 0, 300, 300));
    room.point(500, 400);
    room.press();
    CHECK(room.desktop.beginMove(second, two.last("press").serial));
    two.told.clear();
    one.told.clear();
    room.desktop.ownerGone(two);
    CHECK(two.told.empty());
    CHECK(!room.desktop.place(second));
    CHECK(room.desktop.focused() == first);
    CHECK(one.count("focus") == 1);
    room.point(510, 400);
    room.release();
    CHECK(one.count("enter") == 1);
    CHECK(two.told.empty());
}

CASE("each finger stays with the window it touched")
{
    Room room;
    Owner one;
    Owner two;
    const WindowId first = room.window(one, room.layer(0, 0, 600, 600));
    const WindowId second = room.window(two, room.layer(0, 0, 200, 200));
    room.desktop.touchDown(room.now, 0, 0.5f, 0.5f);
    room.desktop.touchDown(room.now, 1, 0.25f, 0.5f);
    CHECK(two.count("touch") == 1 && one.count("touch") == 1);
    CHECK(room.desktop.focused() == second);
    room.desktop.touchMoved(room.now, 0, 0.1f, 0.1f);
    CHECK(two.last("slide").at.x == 100 - 400);
    CHECK(one.count("slide") == 0);
    CHECK(room.desktop.beginMove(first, one.last("touch").serial));
    CHECK(one.count("cancel") == 1);
    room.desktop.touchMoved(room.now, 1, 0.35f, 0.5f);
    CHECK(room.at(first, 300, 100, 600, 600));
    room.desktop.touchUp(room.now, 1);
    room.desktop.touchUp(room.now, 0);
    CHECK(one.count("lift") == 0 && two.count("lift") == 1);
}

CASE("the cursor of a client is used only with the serial of its enter")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    room.window(owner, root);
    const LayerId picture = room.layer(0, 0, 24, 24);
    room.point(500, 400);
    CHECK(!room.desktop.setCursor(owner, owner.last("enter").serial + 100, picture, {4, 4}));
    CHECK(room.desktop.setCursor(owner, owner.last("enter").serial, picture, {4, 4}));
    std::optional<Rect> place = room.desktop.scene().bounds(picture, room.now);
    CHECK(place && place->x == 496 && place->y == 396);
    room.point(20, 20);
    const std::vector<Item> items = room.desktop.scene().frame({{0, 0, 1000, 800}, 1}, room.now).items;
    CHECK(std::ranges::none_of(items, [&](const Item &item) {
        return item.layer == picture;
    }));
    CHECK(!items.empty() && items.back().buffer);
}

CASE("windows keep to their edge when the screen or the room around the panels changes")
{
    Room room;
    Owner owner;
    Owner shell;
    const auto stand = [&](Rect place) {
        const WindowId window = room.window(owner, room.layer(0, 0, place.width, place.height), ++room.layers);
        const Rect from = *room.desktop.place(window);
        room.point(from.x + from.width / 2, from.y + from.height / 2);
        room.press();
        CHECK(room.desktop.beginMove(window, owner.last("press").serial));
        room.point(place.x + place.width / 2, place.y + place.height / 2);
        room.release();
        CHECK(room.at(window, place.x, place.y, place.width, place.height));
        return window;
    };
    const WindowId free = stand({300, 200, 200, 100});
    const WindowId low = stand({100, 500, 200, 300});
    const WindowId corner = stand({800, 0, 200, 200});
    const WindowId big = stand({0, 20, 1000, 780});
    const LayerId bar = room.layer(0, 0, 1000, 56);
    const WindowId panel = room.desktop.open(shell, 2, bar, WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 56}, .reserve = 56});
    room.obey(shell, panel);
    CHECK(room.at(free, 300, 200, 200, 100));
    CHECK(room.at(low, 100, 445, 200, 300));
    CHECK(room.at(corner, 800, 0, 200, 200));
    CHECK(owner.last("configure").size.height == 745);
    CHECK(big);

    room.point(500, 400);
    room.desktop.addScreen({1, {100, 50, 800, 600}, 1, 60000});
    CHECK(room.at(free, 400, 250, 200, 100));
    CHECK(room.at(low, 200, 495, 200, 300));
    CHECK(room.at(corner, 700, 50, 200, 200));
    CHECK(room.desktop.pointer().x == 500 && room.desktop.pointer().y == 350);
}

CASE("windows of a lost screen move to the one that is left")
{
    Room room;
    Owner owner;
    room.desktop.addScreen({2, {1000, 0, 500, 500}, 2, 60000});
    room.desktop.setManners({.crossing = 0});
    room.desktop.pointerMoved(room.now, 801, 0);
    CHECK(room.desktop.pointer().x == 1300);
    const WindowId window = room.window(owner, room.layer(0, 0, 200, 200));
    CHECK(room.at(window, 1150, 150, 200, 200));
    room.desktop.removeScreen(2);
    const std::optional<Rect> place = room.desktop.place(window);
    CHECK(place && place->right() <= 1000);
    CHECK(room.desktop.pointer().x < 1000);
}

CASE("keys that are held are told to the next window and doubles are dropped")
{
    Room room;
    Owner one;
    Owner two;
    const WindowId first = room.window(one, room.layer(0, 0, 600, 600));
    CHECK(first);
    room.desktop.key(room.now, 29, true);
    room.desktop.key(room.now, 29, true);
    room.desktop.setModifiers({4, 0, 0, 0});
    room.desktop.setModifiers({4, 0, 0, 0});
    CHECK(one.count("key down") == 1);
    CHECK(one.last("modifiers").code == 4);
    room.window(two, room.layer(0, 0, 200, 200));
    CHECK(two.last("focus").keys == std::vector<uint32_t>{29});
    CHECK(two.last("modifiers").code == 4);
    room.desktop.key(room.now, 29, false);
    room.desktop.key(room.now, 29, false);
    CHECK(two.count("key up") == 1 && one.count("key up") == 0);
}

CHECK_MAIN

CASE("a panel keeps its edge free and maximised windows follow")
{
    Room room;
    Owner shell;
    Owner owner;
    const LayerId wall = room.layer(0, 0, 1000, 800);
    const WindowId background = room.desktop.open(shell, 1, wall, WindowKind::Docked);
    CHECK(shell.list().empty());
    room.desktop.setLevel(background, DesktopLevel);
    room.desktop.setKeys(background, Keys::OnClick);
    room.desktop.setDock(background, {.edges = allEdges, .reserve = -1});
    CHECK(shell.last("configure").size.width == 1000 && shell.last("configure").size.height == 800);
    room.obey(shell, background);

    const WindowId window = room.window(owner, room.layer(0, 0, 400, 300));
    room.desktop.setState(window, Maximised, true);
    CHECK(owner.last("configure").size.height == 800);

    const LayerId bar = room.layer(0, 0, 1000, 56);
    const WindowId panel = room.desktop.open(shell, 2, bar, WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 56}, .reserve = 56});
    CHECK(shell.last("configure").size.width == 1000 && shell.last("configure").size.height == 56);
    CHECK(room.desktop.room(1).height == 800);
    room.obey(shell, panel);
    CHECK(room.at(panel, 0, 744, 1000, 56));
    CHECK(room.at(background, 0, 0, 1000, 800));
    CHECK(room.desktop.room(1).height == 744);
    CHECK(owner.last("configure").size.height == 744);
    CHECK(owner.room.height == 744);
    CHECK(room.desktop.focused() == window);

    room.desktop.closeWindow(panel);
    CHECK(room.desktop.room(1).height == 800);
    CHECK(owner.last("configure").size.height == 800);
}

CASE("docked windows stand where their edges and margins say")
{
    const Rect room{100, 50, 1000, 800};
    const Dock corner{.edges = TopEdge | RightEdge, .size = {412, 300}, .margins = {5, 10, 20, 30}};
    CHECK(dockSize(corner, room).width == 412);
    CHECK(dockPlace(corner, room, {412, 300}).x == 1100 - 20 - 412 && dockPlace(corner, room, {412, 300}).y == 60);
    const Dock middle{.size = {200, 100}, .margins = {5, 10, 20, 30}};
    CHECK(dockPlace(middle, room, {200, 100}).x == 500 && dockPlace(middle, room, {200, 100}).y == 400);
    const Dock wide{.edges = LeftEdge | RightEdge | TopEdge, .size = {0, 40}, .margins = {5, 6, 15, 7}, .reserve = 40};
    CHECK(dockSize(wide, room).width == 980);
    CHECK(dockPlace(wide, room, dockSize(wide, room)).x == 105);
    CHECK((roomBeside(wide, room) == Rect{100, 96, 1000, 754}));
    CHECK((roomBeside({.edges = LeftEdge | TopEdge, .reserve = 40}, room) == room));
    CHECK((roomBeside({.edges = RightEdge, .reserve = 5000}, room) == Rect{100, 50, 0, 800}));
}

CASE("the levels decide what is in front, and full screen covers the panel only with the focus")
{
    Room room;
    Owner shell;
    Owner owner;
    const LayerId bar = room.layer(0, 0, 1000, 56);
    const WindowId panel = room.desktop.open(shell, 2, bar, WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 56}, .reserve = 56});
    room.obey(shell, panel);
    const LayerId big = room.layer(0, 0, 1000, 800);
    const WindowId window = room.window(owner, big, 1);
    const LayerId small = room.layer(0, 0, 200, 100);
    const auto front = [&](float x, float y) {
        room.point(x, y);
        const Told &shellSaw = shell.last("enter");
        const Told &ownerSaw = owner.last("enter");
        return shellSaw.serial > ownerSaw.serial ? shellSaw.target : ownerSaw.target;
    };
    room.desktop.setState(window, FullScreen, true);
    room.obey(owner, window);
    CHECK(front(20, 780) == big);
    CHECK(front(20, 20) == big);

    const WindowId second = room.window(owner, small, 2);
    CHECK(room.desktop.focused() == second);
    room.point(20, 21);
    CHECK(front(20, 780) == bar);
    room.desktop.activate(window);
    room.point(20, 21);
    CHECK(front(20, 780) == big);
}

CASE("a window that never takes keys leaves the focus alone, and closing gives it to the window used before")
{
    Room room;
    Owner owner;
    Owner shell;
    const WindowId first = room.window(owner, room.layer(0, 0, 300, 300), 1);
    const WindowId second = room.window(owner, room.layer(0, 0, 300, 300), 2);
    const WindowId third = room.window(owner, room.layer(0, 0, 300, 300), 3);
    room.desktop.activate(first);
    room.desktop.activate(third);
    CHECK(room.desktop.focused() == third);

    const LayerId tip = room.layer(0, 0, 100, 40);
    const WindowId tooltip = room.desktop.open(shell, 9, tip, WindowKind::Normal);
    room.desktop.setKeys(tooltip, Keys::Never);
    room.desktop.setLevel(tooltip, PopupLevel);
    room.desktop.setPlace(tooltip, {700, 600});
    room.obey(shell, tooltip);
    CHECK(room.at(tooltip, 700, 600, 100, 40));
    CHECK(room.desktop.focused() == third);
    room.point(710, 610);
    room.press();
    room.release();
    CHECK(room.desktop.focused() == third);
    CHECK(shell.count("press") == 1);

    room.desktop.closeWindow(third);
    CHECK(room.desktop.focused() == first);
    room.desktop.closeWindow(first);
    CHECK(room.desktop.focused() == second);
}

CASE("a dialog opens over its parent and stays in front of it")
{
    Room room;
    Owner owner;
    const LayerId below = room.layer(0, 0, 400, 300);
    const WindowId window = room.window(owner, below, 1);
    room.desktop.setPlace(window, {100, 100});
    const LayerId above = room.layer(0, 0, 200, 100);
    const WindowId dialog = room.desktop.open(owner, 2, above, WindowKind::Normal);
    room.desktop.setParent(dialog, window);
    room.obey(owner, dialog);
    CHECK(room.at(dialog, 200, 200, 200, 100));
    room.point(110, 110);
    room.press();
    room.release();
    CHECK(room.desktop.focused() == window);
    room.point(210, 210);
    CHECK(owner.last("enter").target == above);
}

CASE("windows cannot become the parents of each other")
{
    Room room;
    Owner owner;
    const WindowId first = room.window(owner, room.layer(0, 0, 400, 300), 1);
    const WindowId second = room.window(owner, room.layer(0, 0, 300, 200), 2);
    const WindowId menu = room.desktop.open(owner, 3, room.layer(0, 0, 100, 100), WindowKind::Popup);
    room.desktop.setParent(second, first);
    room.desktop.setParent(first, second);
    CHECK(room.desktop.setPopup(menu, second, {}, false));
    room.obey(owner, menu);
    const WindowId deeper = room.desktop.open(owner, 4, room.layer(0, 0, 100, 100), WindowKind::Popup);
    room.desktop.setParent(first, deeper);
    CHECK(!room.desktop.setPopup(deeper, menu, {}, false));
    CHECK(!room.desktop.setPopup(deeper, first, {}, false));
    room.point(500, 400);
    room.press();
    room.release();
    CHECK(room.desktop.focused() != 0);
}

CASE("a dialog of another program joins a window by its token")
{
    Room room;
    Owner owner;
    Owner stranger;
    Watched watcher;
    room.desktop.watch(watcher);
    const std::string token = "0123456789abcdef";
    const WindowId window = room.window(owner, room.layer(0, 0, 400, 300), 1);
    room.desktop.setPlace(window, {100, 100});
    const WindowId other = room.window(owner, room.layer(0, 0, 50, 50), 2);
    CHECK(room.desktop.share(window, token) && room.desktop.share(window, token));
    CHECK(!room.desktop.share(other, token));

    const WindowId dialog = room.desktop.open(stranger, 1, room.layer(0, 0, 200, 100), WindowKind::Normal);
    room.desktop.join(dialog, token);
    room.obey(stranger, dialog);
    CHECK(room.at(dialog, 200, 200, 200, 100));
    const auto parentOf = [&](WindowId id) {
        room.desktop.publish();
        return watcher.known.at(id).parent;
    };
    CHECK(parentOf(dialog) == window && parentOf(other) == 0);

    room.desktop.join(window, token);
    CHECK(parentOf(window) == 0);
    room.desktop.join(other, "a token of nobody");
    CHECK(parentOf(other) == 0);
    room.desktop.join(other, "fedcba9876543210");
    room.desktop.share(window, "fedcba9876543210");
    CHECK(parentOf(other) == window && parentOf(dialog) == window);
    room.desktop.setParent(other, 0);
    room.desktop.share(window, "");
    room.desktop.share(window, "fedcba9876543210");
    CHECK(parentOf(other) == 0);

    room.desktop.setParent(dialog, 0);
    room.desktop.join(dialog, token);
    CHECK(parentOf(dialog) == 0);
    CHECK(room.desktop.share(other, token));
    CHECK(parentOf(dialog) == other);
    room.desktop.join(dialog, "");
    CHECK(parentOf(dialog) == 0);
    room.desktop.unwatch(watcher);
}

CASE("a program that is being started is announced until its window has the keyboard")
{
    using Launches = std::vector<std::pair<std::string, size_t>>;
    Room room;
    Owner owner;
    Watched watcher;
    const WindowId panel = room.window(owner, room.layer(0, 0, 400, 300), 1);
    room.desktop.setApp(panel, "org.Panel");
    room.desktop.watch(watcher);
    CHECK(watcher.launches.empty());
    room.desktop.grantActivation(0, 0, "org.One", false);
    room.desktop.publish();
    CHECK(watcher.launches.empty());
    room.desktop.grantActivation(0, 0, "org.One", true);
    room.desktop.publish();
    CHECK((watcher.launches == Launches{{"org.One", 1}}));
    room.desktop.grantActivation(0, 0, "org.One", true);
    room.desktop.publish();
    room.desktop.publish();
    CHECK((watcher.launches == Launches{{"org.One", 1}, {"org.One", 1}}));
    Watched late;
    room.desktop.watch(late);
    CHECK((late.launches == Launches{{"org.One", 1}}));
    const LayerId root = room.layer(0, 0, 300, 200);
    const WindowId window = room.desktop.open(owner, 2, root, WindowKind::Normal);
    room.desktop.setApp(window, "org.One");
    room.obey(owner, window);
    room.desktop.publish();
    CHECK(room.desktop.focused() == window);
    CHECK((watcher.launches == Launches{{"org.One", 1}, {"org.One", 1}, {"", 2}}));
    room.desktop.grantActivation(0, 0, "org.One", true);
    room.desktop.publish();
    CHECK(watcher.launches.back() == (std::pair<std::string, size_t>{"", 2}));
    room.desktop.unwatch(watcher);
    room.desktop.unwatch(late);
}

CASE("a new window stands in the middle and steps aside when it would hide another")
{
    Room room;
    Owner owner;
    const WindowId first = room.window(owner, room.layer(0, 0, 401, 301), 1);
    CHECK(room.at(first, 299, 249, 401, 301));
    const WindowId second = room.window(owner, room.layer(0, 0, 401, 301), 2);
    CHECK(room.at(second, 319, 265, 401, 301));
    const WindowId third = room.window(owner, room.layer(0, 0, 401, 301), 3);
    CHECK(room.at(third, 339, 281, 401, 301));
    const WindowId small = room.window(owner, room.layer(0, 0, 100, 100), 4);
    CHECK(room.at(small, 450, 350, 100, 100));
    const WindowId large = room.window(owner, room.layer(0, 0, 900, 700), 5);
    CHECK(room.at(large, 50, 50, 900, 700));
}

CASE("a window that opens at the pointer has its corner there and stays on the screen")
{
    Room room;
    Owner owner;
    const auto open = [&](float x, float y, uint32_t object) {
        room.point(x, y);
        const WindowId id = room.desktop.open(owner, object, room.layer(0, 0, 200, 100), WindowKind::Normal);
        room.desktop.setHints(id, UnderPointer);
        room.obey(owner, id);
        return id;
    };
    CHECK(room.at(open(123, 234, 1), 123, 234, 200, 100));
    CHECK(room.at(open(950, 790, 2), 800, 700, 200, 100));
}

CASE("a window is kept above or below the others until it is told otherwise")
{
    Room room;
    Owner owner;
    Watched watched;
    const WindowId first = room.window(owner, room.layer(0, 0, 200, 100), 1);
    const WindowId second = room.window(owner, room.layer(0, 0, 200, 100), 2);
    const WindowId third = room.window(owner, room.layer(0, 0, 200, 100), 3);
    room.desktop.watch(watched);
    const auto order = [&](std::vector<WindowId> wanted) {
        room.desktop.publish();
        return watched.stack == wanted;
    };
    constexpr uint32_t keepAbove = 3, keepBelow = 4;
    CHECK(order({first, second, third}));
    room.desktop.setState(first, KeptAbove, true);
    CHECK(order({second, third, first}));
    CHECK(watched.known[first].states & KeptAbove && watched.known[first].level == NormalLevel);
    room.desktop.activate(second);
    CHECK(order({third, second, first}));
    room.desktop.setState(first, KeptBelow, true);
    CHECK(order({first, third, second}));
    CHECK((watched.known[first].states & (KeptAbove | KeptBelow)) == KeptBelow);
    room.desktop.activate(first);
    CHECK(order({first, third, second}));
    room.desktop.setState(first, FullScreen, true);
    room.obey(owner, first);
    CHECK(order({first, third, second}));
    room.desktop.setState(first, FullScreen, false);
    room.obey(owner, first);
    room.desktop.shortcutWindowCommand(first, keepBelow);
    CHECK(order({first, third, second}));
    room.desktop.shortcutWindowCommand(third, keepAbove);
    CHECK(order({first, second, third}));
    room.desktop.activate(second);
    CHECK(order({first, second, third}));
    room.desktop.shortcutWindowCommand(second, keepAbove);
    CHECK(order({first, third, second}));
    room.desktop.shortcutWindowCommand(third, keepAbove);
    CHECK(order({first, third, second}));
    room.desktop.shortcutWindowCommand(second, keepAbove);
    CHECK(order({first, third, second}));
    CHECK(!(watched.known[second].states & (KeptAbove | KeptBelow)));
    room.desktop.unwatch(watched);
}

CASE("the desk hears of windows, their order and their end")
{
    Room room;
    Owner owner;
    const WindowId first = room.window(owner, room.layer(0, 0, 300, 300), 1);
    room.desktop.setTitle(first, "One");
    Watched watcher;
    room.desktop.watch(watcher);
    CHECK(watcher.known.size() == 1 && watcher.known[first].title == "One" && watcher.known[first].process == 77);
    CHECK(watcher.known[first].states == (Focused | Resizable));
    const WindowId second = room.desktop.open(owner, 2, room.layer(0, 0, 200, 200), WindowKind::Normal);
    room.desktop.publish();
    CHECK(watcher.opened == 2 && watcher.known[second].states & Unseen && !(watcher.known[second].states & Focused));
    CHECK((watcher.stack == std::vector<WindowId>{first}));
    room.obey(owner, second);
    room.desktop.setLimits(second, {200, 200}, {200, 200});
    room.desktop.publish();
    CHECK(watcher.opened == 2 && watcher.known[second].states == Focused);
    CHECK((watcher.stack == std::vector<WindowId>{first, second}));
    room.desktop.activate(first);
    room.desktop.publish();
    CHECK((watcher.stack == std::vector<WindowId>{second, first}));
    room.desktop.setState(first, Minimised, true);
    room.desktop.publish();
    CHECK(watcher.known[first].states & Minimised);
    CHECK((watcher.stack == std::vector<WindowId>{second, first}));
    room.desktop.activate(first);
    CHECK(room.desktop.focused() == first);
    room.desktop.showDesktop(true);
    room.desktop.publish();
    CHECK(watcher.desktop);
    room.desktop.closeWindow(second);
    room.desktop.publish();
    CHECK(!watcher.known.contains(second));
    room.desktop.unwatch(watcher);
}

CASE("a framed window waits for its title bar and stands below it")
{
    FramedRoom room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.framed(owner, root);
    CHECK(!room.desktop.place(window));
    CHECK(owner.room.width == 1000 && owner.room.height == 752);
    const LayerId bar = room.bar(window);
    CHECK(room.at(window, 300, 274, 400, 300));
    CHECK((room.desktop.scene().bounds(bar, 0) == Rect{300, 226, 400, 48}));
    CHECK(room.desktop.focused() == window);

    room.size(root, 500, 200);
    room.desktop.committed(owner);
    CHECK((room.desktop.scene().bounds(bar, 0) == Rect{300, 226, 500, 48}));
}

CASE("a window that moves under a resting pointer is not told that the pointer moved, its title bar is")
{
    FramedRoom room;
    Owner owner;
    const WindowId window = room.framed(owner, room.layer(0, 0, 400, 300));
    const LayerId bar = room.bar(window);
    room.point(350, 300);
    CHECK(owner.last("motion").at.x == 50);
    owner.told.clear();
    room.desktop.setPlace(window, {310, 236});
    room.desktop.committed(owner);
    CHECK(room.at(window, 310, 284, 400, 300) && owner.list().empty());
    room.point(351, 300);
    CHECK(owner.list() == "motion" && owner.last("motion").at.x == 41 && owner.last("motion").at.y == 16);
    room.point(400, 250);
    CHECK(room.framer.last("enter").target == bar);
    room.framer.told.clear();
    room.desktop.setPlace(window, {320, 236});
    room.desktop.committed(owner);
    CHECK(room.framer.list() == "motion" && room.framer.last("motion").at.x == 80);
}

CASE("a window that comes under a resting pointer is entered when the stack changes, the wheel turns or the pointer moves")
{
    FramedRoom room;
    Owner first;
    Owner second;
    const WindowId below = room.framed(first, room.layer(0, 0, 400, 300));
    const WindowId window = room.framed(second, room.layer(0, 0, 400, 300));
    room.bar(below);
    room.bar(window);
    room.desktop.setPlace(below, {0, 0});
    room.desktop.setPlace(window, {500, 300});
    room.point(100, 200);
    CHECK(first.count("enter") == first.count("leave") + 1 && second.count("enter") == second.count("leave"));
    const auto told = [&](const Owner &owner) {
        return std::array{owner.count("enter"), owner.count("leave"), owner.count("motion"), owner.count("axis")};
    };
    const std::array<size_t, 4> nothing{};
    const auto bring = [&](Point place) {
        room.desktop.setPlace(window, place);
        first.told.clear();
        second.told.clear();
        room.desktop.committed(second);
        CHECK(told(first) == nothing && told(second) == nothing);
    };
    bring({50, 50});
    room.desktop.pointerAxis(room.now, false, 10, 120, 0, false);
    CHECK((told(first) == std::array<size_t, 4>{0, 1, 0, 0} && told(second) == std::array<size_t, 4>{1, 0, 0, 1}));
    bring({500, 300});
    room.point(101, 200);
    CHECK((told(second) == std::array<size_t, 4>{0, 1, 0, 0} && told(first) == std::array<size_t, 4>{1, 0, 0, 0}));
    bring({50, 50});
    room.desktop.activate(below);
    room.desktop.activate(window);
    room.desktop.committed(second);
    CHECK(first.count("leave") == 1 && second.count("enter") == 1);
    first.told.clear();
    second.told.clear();
    room.desktop.setState(window, Minimised, true);
    CHECK((told(second) == std::array<size_t, 4>{0, 1, 0, 0} && told(first) == std::array<size_t, 4>{1, 0, 0, 0}));
    room.desktop.activate(window);
    CHECK(first.count("leave") == 1 && second.count("enter") == 1);
    room.desktop.closeWindow(window);
    CHECK(first.count("enter") == 2);
}

CASE("a window does not wait for ever when nobody draws its title bar")
{
    FramedRoom room;
    Owner owner;
    const WindowId window = room.framed(owner, room.layer(0, 0, 400, 300));
    room.desktop.publish();
    CHECK(!room.desktop.place(window));
    room.now += 200000000;
    room.desktop.publish();
    CHECK(!room.desktop.place(window));
    room.now += 60000000;
    room.desktop.publish();
    CHECK(room.at(window, 300, 274, 400, 300));

    room.desktop.ownerGone(room.framer);
    Owner other;
    CHECK(room.desktop.place(room.framed(other, room.layer(0, 0, 100, 100))));
}

CASE("a frame is part of the size when a window is maximised, and gone in full screen")
{
    FramedRoom room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.framed(owner, root);
    const LayerId bar = room.bar(window);
    room.desktop.setState(window, Maximised, true);
    CHECK(owner.last("configure").size.width == 1000 && owner.last("configure").size.height == 752);
    room.size(root, 1000, 752);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 48, 1000, 752));
    room.desktop.setState(window, FullScreen, true);
    CHECK(owner.last("configure").size.height == 800);
    CHECK(room.at(window, 0, 48, 1000, 752));
    room.size(root, 1000, 800);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 0, 1000, 800));
    room.point(500, 10);
    CHECK(owner.last("enter").target == root && room.framer.count("enter") == 0);
    room.desktop.setState(window, FullScreen, false);
    room.desktop.setState(window, Maximised, false);
    CHECK(owner.last("configure").size.width == 400 && owner.last("configure").size.height == 300);
    room.size(root, 400, 300);
    room.obey(owner, window);
    CHECK(room.at(window, 300, 274, 400, 300));
    CHECK((room.desktop.scene().bounds(bar, 0) == Rect{300, 226, 400, 48}));
}

CASE("the title bar belongs to the one who draws it, and can move the window")
{
    FramedRoom room;
    Owner owner;
    const WindowId below = room.framed(owner, room.layer(0, 0, 400, 300), 1);
    room.bar(below);
    const WindowId window = room.framed(owner, room.layer(0, 0, 200, 100), 2);
    const LayerId bar = room.bar(window);
    room.desktop.activate(below);
    room.desktop.setPlace(window, {600, 100});
    owner.told.clear();
    room.point(610, 120);
    CHECK(room.framer.last("enter").target == bar);
    NEAR(room.framer.last("enter").at.x, 10, 0.01);
    NEAR(room.framer.last("enter").at.y, 20, 0.01);
    CHECK(owner.count("enter") == 0);
    room.press();
    CHECK(room.desktop.focused() == below);
    const uint32_t serial = room.framer.last("press").serial;
    CHECK(!room.desktop.beginMove(window, serial));
    CHECK(!room.desktop.beginMove(owner, window, serial));
    CHECK(!room.desktop.beginMove(room.framer, below, serial));
    room.point(613, 121);
    CHECK(room.desktop.beginMove(room.framer, window, serial));
    CHECK(room.framer.last("leave").target == bar);
    room.point(630, 150);
    CHECK(room.at(window, 620, 178, 200, 100));
    room.release();
}

CASE("a maximised window comes off under the pointer when its title bar is pulled")
{
    FramedRoom room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.framed(owner, root);
    room.bar(window);
    room.desktop.setState(window, Maximised, true);
    room.size(root, 1000, 752);
    room.obey(owner, window);
    const auto pull = [&](float x, float y) {
        room.point(x, y);
        room.press();
        CHECK(room.desktop.beginMove(room.framer, window, room.framer.last("press").serial));
        CHECK(owner.last("configure").size.width == 1000);
    };
    pull(750, 25);
    room.point(750 - 62, 25 + 49);
    room.point(750 + 62, 25);
    CHECK(owner.last("configure").size.width == 1000);
    CHECK(room.at(window, 0, 48, 1000, 752));
    room.point(760, 25 + 50);
    CHECK(owner.last("configure").size.width == 400 && owner.last("configure").size.height == 300);
    CHECK(!(owner.last("configure").states & Maximised));
    room.point(760.5f, 85);
    CHECK(room.at(window, 0, 48, 1000, 752));
    room.size(root, 400, 300);
    room.obey(owner, window);
    CHECK(room.at(window, 460.5f, 85 - 348 / 32.0f + 48, 400, 300));
    room.point(770.25f, 95.5f);
    CHECK(room.at(window, 470.25f, 95.5f - 348 / 32.0f + 48, 400, 300));
    room.release();

    room.desktop.setPlace(window, {300, 200});
    room.desktop.setState(window, Maximised, true);
    room.size(root, 1000, 752);
    room.obey(owner, window);
    pull(500, 25);
    room.point(500 - 63, 25);
    CHECK(owner.last("configure").size.width == 400);
    room.size(root, 400, 300);
    room.obey(owner, window);
    CHECK(room.at(window, 237, 25 - 348 / 32.0f + 48, 400, 300));
    room.desktop.key(room.now, 1, true);
    room.desktop.key(room.now, 1, false);
    CHECK(owner.last("configure").states & Maximised);
    room.size(root, 1000, 752);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 48, 1000, 752));
    room.release();
    room.desktop.setState(window, Maximised, false);
    room.size(root, 400, 300);
    room.obey(owner, window);
    CHECK(room.at(window, 300, 248, 400, 300));
}

CASE("the strip around a framed window pulls its edges")
{
    FramedRoom room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.framed(owner, root);
    room.bar(window);
    owner.told.clear();
    room.point(295, 400);
    CHECK(owner.count("enter") == 0 && room.framer.count("enter") == 0);
    room.press();
    CHECK(!(owner.last("configure").states & Resizing));
    room.point(275, 420);
    CHECK(owner.last("configure").states & Resizing && owner.last("configure").size.width == 400);
    room.obey(owner, window);
    CHECK(owner.last("configure").size.width == 420 && owner.last("configure").size.height == 300);
    room.size(root, 420, 300);
    room.obey(owner, window);
    CHECK(room.at(window, 280, 274, 420, 300));
    room.release();
    room.obey(owner, window);
    CHECK(!(owner.last("configure").states & Resizing));

    room.point(275, 220);
    room.press();
    room.point(265, 200);
    CHECK(owner.last("configure").states & Resizing);
    room.release();
    room.obey(owner, window);

    room.point(270, 400);
    room.press();
    CHECK(!(owner.last("configure").states & Resizing));
    room.release();

    room.desktop.setLimits(window, {420, 300}, {420, 300});
    room.point(275, 400);
    room.press();
    CHECK(!(owner.last("configure").states & Resizing));
    room.release();
}

CASE("the Meta key lets the pointer move and stretch a window anywhere")
{
    Room room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 300, 300);
    const WindowId window = room.window(owner, root);
    room.desktop.setModifiers({.depressed = 1 << 6});
    room.point(500, 400);
    owner.told.clear();
    room.press();
    CHECK(owner.count("press") == 0);
    room.point(520, 410);
    CHECK(room.at(window, 370, 260, 300, 300));
    room.release();
    room.point(660, 550);
    room.desktop.pointerButton(room.now, 0x111, true);
    CHECK(owner.last("configure").states & Resizing);
    room.obey(owner, window);
    room.point(680, 560);
    CHECK(owner.last("configure").size.width == 320 && owner.last("configure").size.height == 310);
    room.desktop.pointerButton(room.now, 0x111, false);
}

CASE("the frames survive the one who drew them")
{
    FramedRoom room;
    Owner owner;
    const WindowId window = room.framed(owner, room.layer(0, 0, 400, 300));
    room.bar(window);
    Owner second;
    CHECK(!room.desktop.offerFrames(second, {{0, 30, 0, 0}, 4, 20}));
    room.desktop.ownerGone(room.framer);
    CHECK(room.at(window, 300, 274, 400, 300));
    room.point(500, 240);
    room.press();
    room.release();
    CHECK(room.desktop.offerFrames(second, {{0, 48, 0, 0}, 8, 20}));
    const LayerId bar = room.layer(0, 0, 10, 10);
    CHECK(room.desktop.setFrame(second, window, bar));
    CHECK((room.desktop.scene().bounds(bar, 0) == Rect{300, 226, 400, 48}));
}

CASE("a window that is already there keeps the size of its content when it gets a frame")
{
    Room room;
    Owner owner;
    Owner framer;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setFramed(window, true);
    room.obey(owner, window);
    CHECK(room.at(window, 300, 250, 400, 300));
    CHECK(room.desktop.offerFrames(framer, {{0, 48, 0, 0}, 8, 20}));
    CHECK(room.desktop.offerFrames(framer, {{0, 48, 0, 0}, 8, 20}));
    CHECK(owner.last("configure").size.width == 400 && owner.last("configure").size.height == 300);
    CHECK(room.at(window, 300, 250, 400, 300));
    room.obey(owner, window);
    CHECK(room.at(window, 300, 298, 400, 300));
    room.desktop.setFramed(window, false);
    CHECK(owner.last("configure").size.width == 400 && owner.last("configure").size.height == 300);
    room.obey(owner, window);
    CHECK(room.at(window, 300, 250, 400, 300));
}

namespace
{
struct Tiles : FramedRoom {
    explicit Tiles(float width = 400, float height = 300, float scale = 1)
    {
        if (scale != 1) {
            desktop.addScreen({.name = 1, .area = {0, 0, 1000, 800}, .scale = scale, .whole = {std::round(1000 * scale) / scale, std::round(800 * scale) / scale}});
        }
        root = layer(0, 0, width, height);
        window = framed(owner, root);
        FramedRoom::bar(window);
        obey(owner, window);
    }
    void follow()
    {
        const auto asked = owner.last("configure").size;
        size(root, asked.width, asked.height);
        obey(owner, window);
    }
    void grabBar()
    {
        point(500, 240);
        press();
        CHECK(desktop.beginMove(framer, window, framer.last("press").serial));
    }

    Owner owner;
    LayerId root = 0;
    WindowId window = 0;
};
}

namespace
{
struct Filled : Tiles {
    using Tiles::Tiles;
    void pull(float x, float y)
    {
        point(x, y);
        press();
        CHECK(desktop.beginMove(framer, window, framer.last("press").serial));
    }
    uint32_t filling() const
    {
        return owner.last("configure").states & anyMaximised;
    }
    Rect stands()
    {
        const auto content = desktop.place(window);
        const auto size = desktop.scene().bounds(root, 0);
        return size ? Rect{content->x, content->y - 48, size->width, size->height + 48} : Rect{};
    }
    void edge(float x, float y)
    {
        point(x, y);
        press();
        release();
        press();
        release();
    }
};
}

CASE("a window fills only the width or only the height, and each side remembers its own place")
{
    Filled room;
    CHECK((room.stands() == Rect{300, 226, 400, 348}));
    room.desktop.setState(room.window, MaximisedAcross, true);
    CHECK(room.filling() == MaximisedAcross);
    CHECK(room.owner.last("configure").size.width == 1000 && room.owner.last("configure").size.height == 300);
    room.follow();
    CHECK((room.stands() == Rect{0, 226, 1000, 348}));
    room.desktop.setState(room.window, MaximisedAlong, true);
    room.follow();
    CHECK(room.filling() == MaximisedAlong && (room.stands() == Rect{300, 0, 400, 800}));
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    CHECK(room.filling() == Maximised && (room.stands() == Rect{0, 0, 1000, 800}));
    room.desktop.setState(room.window, MaximisedAcross, true);
    room.follow();
    CHECK(room.filling() == MaximisedAcross && (room.stands() == Rect{0, 226, 1000, 348}));
    room.desktop.setState(room.window, FullScreen, true);
    room.follow();
    room.desktop.setState(room.window, FullScreen, false);
    room.follow();
    CHECK(room.filling() == MaximisedAcross && (room.stands() == Rect{0, 226, 1000, 348}));
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK(room.filling() == 0 && (room.stands() == Rect{300, 226, 400, 348}));
}

CASE("a window asked twice before it answers still knows its own size")
{
    Filled room;
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    room.desktop.setState(room.window, MaximisedAlong, true);
    room.desktop.setState(room.window, Maximised, false);
    room.desktop.setState(room.window, Maximised, true);
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK((room.stands() == Rect{300, 226, 400, 348}));
}

CASE("a window that fills the width moves up and down, and comes off when it is pulled aside")
{
    Filled room;
    room.desktop.setState(room.window, MaximisedAcross, true);
    room.follow();
    room.pull(500, 240);
    room.point(540, 300);
    CHECK((room.stands() == Rect{0, 286, 1000, 348}) && room.filling() == MaximisedAcross);
    room.desktop.key(room.now, 1, true);
    room.desktop.key(room.now, 1, false);
    room.follow();
    CHECK((room.stands() == Rect{0, 226, 1000, 348}) && room.filling() == MaximisedAcross);
    room.release();

    room.pull(500, 240);
    room.point(500, 300);
    room.release();
    CHECK((room.stands() == Rect{0, 286, 1000, 348}));
    room.pull(500, 300);
    room.point(500 + 63, 300);
    CHECK(room.filling() == 0 && room.owner.last("configure").size.width == 400 && room.owner.last("configure").size.height == 300);
    room.follow();
    CHECK((room.stands() == Rect{363, 286, 400, 348}));
    room.release();

    room.desktop.setState(room.window, MaximisedAlong, true);
    room.follow();
    CHECK((room.stands() == Rect{363, 0, 400, 800}));
    room.pull(500, 20);
    room.point(560, 69);
    CHECK((room.stands() == Rect{423, 0, 400, 800}));
    room.point(560, 71);
    CHECK(room.filling() == 0);
    room.follow();
    room.release();
    CHECK(room.stands().height == 348 && room.stands().x == 423);
}

CASE("at a scale with a remainder a tall window beside panels stays tall while it moves aside")
{
    for (const float height : {799.0f, 800.0f, 801.0f}) {
        Filled room(400, 300, 1.05f);
        room.desktop.addScreen({.name = 1, .area = {0, 0, 1000, height}, .scale = 1.05f, .whole = {1000, std::round(height * 1.05f) / 1.05f}});
        Owner shell;
        for (const uint32_t edge : {TopEdge, BottomEdge}) {
            const uint32_t object = edge + 1;
            const WindowId panel = room.desktop.open(shell, object, room.layer(0, 0, 1000, 36), WindowKind::Docked);
            room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | edge, .size = {0, 36}, .reserve = 36});
            room.obey(shell, panel);
        }
        room.desktop.setState(room.window, MaximisedAlong, true);
        room.follow();
        const Rect tall = room.stands();
        CHECK(room.filling() == MaximisedAlong && std::abs(tall.y - 36) < 1 && std::abs(tall.height - (height - 72)) < 1.5f);
        for (const float down : {0.5f, 2.0f, 30.0f, -2.0f, -10.0f}) {
            room.pull(500, 50);
            room.point(560, 50 + down);
            CHECK(room.filling() == MaximisedAlong && room.stands().y == tall.y && std::abs(room.stands().x - tall.x - 60) < 1);
            room.point(500, 50);
            room.release();
        }
    }
}

CASE("a tall window that was moved aside stays there when it is small again")
{
    Filled room;
    room.desktop.setState(room.window, MaximisedAlong, true);
    room.follow();
    room.pull(500, 20);
    room.point(560, 20);
    room.release();
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK((room.stands() == Rect{360, 226, 400, 348}));
    room.desktop.setState(room.window, MaximisedAcross, true);
    room.follow();
    room.pull(500, 240);
    room.point(500, 300);
    room.release();
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK((room.stands() == Rect{360, 286, 400, 348}));
}

CASE("beside the edge of a window the right button asks for its menu and the middle button does nothing")
{
    Filled room;
    Watched watcher;
    room.desktop.watch(watcher);
    Owner other;
    const WindowId front = static_cast<Room &>(room).window(other, room.layer(0, 0, 100, 100), 9);
    const uint32_t aside = 0x112;
    const uint32_t menu = 0x111;
    room.point(705, 400);
    CHECK(room.desktop.focused() == front);
    room.desktop.pointerButton(room.now, aside, true);
    room.desktop.pointerButton(room.now, aside, false);
    CHECK(watcher.menus.empty());
    room.desktop.pointerButton(room.now, menu, true);
    room.desktop.pointerButton(room.now, menu, false);
    CHECK(watcher.menus.size() == 1 && watcher.menus.front().first == room.window && watcher.menus.front().second.x == 705);
    CHECK(room.desktop.focused() == front);
    room.press();
    room.release();
    CHECK(room.desktop.focused() == room.window);
}

CASE("a resting pointer keeps its shape when the frame under it changes its size")
{
    Filled room;
    room.point(705, 400);
    const uint32_t aside = room.desktop.cursorShape();
    room.point(690, 240);
    CHECK(aside != 1 && room.desktop.cursorShape() == 1);
    const auto wide = [&](float width) {
        room.size(room.root, width, 300);
        room.desktop.committed(room.owner);
    };
    wide(385);
    CHECK(room.framer.count("leave") == 1 && room.desktop.cursorShape() == 1);
    room.point(690, 241);
    const uint32_t corner = room.desktop.cursorShape();
    CHECK(corner != 1 && corner != aside);
    wide(400);
    CHECK(room.framer.count("enter") == 2 && room.desktop.cursorShape() == corner);
    room.point(690, 240);
    CHECK(room.desktop.cursorShape() == 1);

    Owner other;
    wide(385);
    room.point(690, 241);
    CHECK(room.desktop.cursorShape() == corner);
    const LayerId cover = room.layer(0, 0, 1000, 800);
    const WindowId above = room.Room::window(other, cover, 2);
    CHECK(room.desktop.cursorShape() == 1);
    room.desktop.setState(above, Minimised, true);
    CHECK(room.desktop.cursorShape() == corner);
}

CASE("clicks on the edges of two windows are not two clicks")
{
    Filled room;
    Owner other;
    const LayerId root = room.layer(0, 0, 200, 100);
    const WindowId second = room.framed(other, root, 2);
    room.FramedRoom::bar(second);
    room.obey(other, second);
    room.desktop.setPlace(second, {20, 500});
    room.desktop.setPlace(room.window, {300, 200});
    room.now += 1'000'000'000;
    for (const Point at : {Point{296, 400}, Point{16, 560}}) {
        room.point(at.x, at.y);
        room.press();
        room.release();
    }
    CHECK(room.filling() == 0 && !(other.last("configure").states & anyMaximised));
    room.press();
    room.release();
    CHECK(room.filling() == 0 && (other.last("configure").states & anyMaximised) == MaximisedAcross);
}

CASE("pulling an edge of a maximised window gives up only that direction")
{
    Filled room;
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    room.desktop.setModifiers({.depressed = 1 << 6});
    const auto stretch = [&](Point from, Point to) {
        room.point(from.x, from.y);
        room.desktop.pointerButton(room.now, 0x111, true);
        room.obey(room.owner, room.window);
        room.point(to.x, to.y);
        room.follow();
    };
    stretch({900, 400}, {800, 400});
    CHECK(room.filling() == MaximisedAlong && (room.stands() == Rect{0, 0, 900, 800}));
    room.desktop.key(room.now, 1, true);
    room.desktop.key(room.now, 1, false);
    room.follow();
    CHECK(room.filling() == Maximised && !(room.owner.last("configure").states & Resizing) && (room.stands() == Rect{0, 0, 1000, 800}));
    room.desktop.pointerButton(room.now, 0x111, false);

    stretch({500, 700}, {500, 600});
    room.desktop.pointerButton(room.now, 0x111, false);
    room.follow();
    CHECK(room.filling() == MaximisedAcross && (room.stands() == Rect{0, 0, 1000, 700}));
    stretch({500, 600}, {500, 550});
    room.desktop.pointerButton(room.now, 0x111, false);
    room.follow();
    CHECK(room.filling() == MaximisedAcross && (room.stands() == Rect{0, 0, 1000, 650}));
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK((room.stands() == Rect{300, 0, 400, 650}));

    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    stretch({950, 750}, {850, 700});
    CHECK(room.filling() == 0 && (room.stands() == Rect{0, 0, 900, 750}));
    room.desktop.pointerButton(room.now, 0x111, false);
}

CASE("a click on the edge resizes nothing, two clicks let the window fill that direction")
{
    Filled room;
    const auto count = room.owner.count("configure");
    room.point(296, 400);
    room.press();
    room.point(290, 403);
    room.release();
    CHECK(room.owner.count("configure") == count);
    room.now += 1'000'000'000;

    room.edge(296, 400);
    room.follow();
    CHECK(room.filling() == MaximisedAcross && (room.stands() == Rect{0, 226, 1000, 348}));
    room.now += 1'000'000'000;
    room.edge(500, 578);
    room.follow();
    CHECK(room.filling() == Maximised);
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    room.now += 1'000'000'000;
    room.edge(500, 222);
    room.follow();
    CHECK(room.filling() == MaximisedAlong && (room.stands() == Rect{300, 0, 400, 800}));
    room.now += 1'000'000'000;
    room.edge(704, 400);
    room.follow();
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    room.now += 1'000'000'000;
    room.edge(297, 224);
    room.follow();
    CHECK(room.filling() == Maximised);
    room.desktop.setState(room.window, Maximised, false);
    room.follow();

    room.now += 1'000'000'000;
    room.point(296, 400);
    room.press();
    room.release();
    room.now += 401'000'000;
    room.press();
    room.release();
    CHECK(room.filling() == 0);
    room.now += 1'000'000'000;
    room.press();
    room.now += 501'000'000;
    room.point(293, 400);
    room.follow();
    room.follow();
    CHECK(room.owner.last("configure").states & Resizing && room.stands().width == 403);
    room.release();
    room.press();
    room.release();
    room.follow();
    CHECK(room.filling() == 0);

    Snapping quiet;
    quiet.fillsFromEdge = false;
    room.desktop.setSnapping(quiet);
    room.now += 1'000'000'000;
    room.edge(293, 400);
    CHECK(room.filling() == 0);
}

CASE("a window that opens maximised goes back to its own size below the panel")
{
    FramedRoom room;
    Owner shell;
    const WindowId panel = room.desktop.open(shell, 1, room.layer(0, 0, 1000, 60), WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | TopEdge, .size = {0, 60}, .reserve = 60});
    room.obey(shell, panel);
    Owner owner;
    const LayerId root = room.layer(0, 0, 0, 0);
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setFramed(window, true);
    room.desktop.setState(window, Maximised, true);
    room.size(root, 1000, 692);
    room.obey(owner, window);
    room.bar(window);
    room.obey(owner, window);
    CHECK(owner.last("configure").size.height == 692 && room.at(window, 0, 108, 1000, 692));
    room.desktop.setState(window, Maximised, false);
    CHECK(owner.last("configure").size.width == 0 && owner.last("configure").size.height == 0);
    room.size(root, 320, 200);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 108, 320, 200));
}

CASE("a window that fills one direction follows the panel and never leaves the screen")
{
    Filled room;
    room.desktop.setState(room.window, MaximisedAlong, true);
    room.follow();
    Owner shell;
    const LayerId strip = room.layer(0, 0, 1000, 60);
    const WindowId panel = room.desktop.open(shell, 1, strip, WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 60}, .reserve = 60});
    room.obey(shell, panel);
    room.follow();
    CHECK((room.stands() == Rect{300, 0, 400, 740}));
    room.desktop.setState(room.window, MaximisedAcross, true);
    room.follow();
    CHECK((room.stands() == Rect{0, 226, 1000, 348}));
}

CASE("half and quarter of the screen, and the way back")
{
    Tiles room;
    room.desktop.setTile(room.window, LeftEdge | TopEdge | BottomEdge);
    CHECK(room.owner.last("configure").size.width == 500 && room.owner.last("configure").size.height == 752);
    CHECK(room.owner.last("configure").states & TiledLeft && !(room.owner.last("configure").states & TiledRight));
    room.follow();
    CHECK(room.at(room.window, 0, 48, 500, 752));
    room.desktop.setTile(room.window, RightEdge | BottomEdge);
    room.follow();
    CHECK(room.at(room.window, 500, 448, 500, 352));
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    CHECK(room.at(room.window, 0, 48, 1000, 752));
    CHECK(!(room.owner.last("configure").states & anyTile));
    room.desktop.setTile(room.window, RightEdge | TopEdge | BottomEdge);
    CHECK(!(room.owner.last("configure").states & Maximised));
    room.follow();
    room.desktop.setTile(room.window, 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("a window pushed with the keys goes to halves and quarters like under KWin")
{
    struct Step {
        uint32_t side;
        uint32_t states;
    };
    constexpr uint32_t left = TiledLeft | TiledTop | TiledBottom;
    constexpr uint32_t right = TiledRight | TiledTop | TiledBottom;
    constexpr uint32_t top = TiledLeft | TiledTop | TiledRight;
    constexpr uint32_t bottom = TiledLeft | TiledBottom | TiledRight;
    Tiles room;
    for (const auto &[side, states] : {Step{LeftEdge, left}, {LeftEdge, left}, {RightEdge, right}, {BottomEdge, TiledRight | TiledBottom}, {BottomEdge, TiledRight | TiledBottom},
                                       {TopEdge, right}, {TopEdge, TiledRight | TiledTop}, {LeftEdge, top}, {BottomEdge, bottom}, {LeftEdge, TiledLeft | TiledBottom},
                                       {RightEdge, bottom}, {TopEdge | RightEdge, TiledRight | TiledTop}}) {
        room.desktop.pushTile(room.window, side);
        CHECK((room.owner.last("configure").states & anyTile) == states);
        room.follow();
    }
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    room.desktop.pushTile(room.window, BottomEdge);
    CHECK((room.owner.last("configure").states & (anyTile | Maximised)) == bottom);
    room.desktop.pushTile(999, BottomEdge);
}

CASE("a window taken from the menu follows the pointer and the arrow keys until a click, Enter or Escape")
{
    Tiles room;
    const auto pointer = [&](float x, float y) {
        return std::abs(room.desktop.pointer().x - x) < 0.01f && std::abs(room.desktop.pointer().y - y) < 0.01f;
    };
    room.desktop.setPlace(room.window, {300, 226});
    room.point(20, 700);
    room.desktop.take(room.window, false);
    CHECK(pointer(500, 400));
    room.point(520, 410);
    CHECK(room.at(room.window, 320, 284, 400, 300));
    for (const uint32_t key : {106u, 106u, 108u, 105u}) {
        room.desktop.key(room.now, key, true);
        room.desktop.key(room.now, key, false);
    }
    CHECK(room.at(room.window, 328, 292, 400, 300) && pointer(528, 418));
    room.desktop.setModifiers({.depressed = 1 << 2});
    room.desktop.key(room.now, 103, true);
    room.desktop.setModifiers({.depressed = 1 << 3});
    room.desktop.key(room.now, 105, true);
    room.desktop.setModifiers({});
    CHECK(room.at(room.window, 296, 291, 400, 300));
    CHECK(room.owner.count("key down") == 0);
    room.press();
    CHECK(room.owner.count("press") == 0);
    room.release();
    room.point(700, 600);
    CHECK(room.at(room.window, 296, 291, 400, 300));

    room.desktop.take(room.window, false);
    room.desktop.key(room.now, 106, true);
    room.desktop.key(room.now, 28, true);
    room.desktop.key(room.now, 106, true);
    CHECK(room.at(room.window, 304, 291, 400, 300) && room.owner.count("key down") == 1);

    room.desktop.take(room.window, true);
    CHECK(pointer(704, 591));
    room.follow();
    room.point(724, 601);
    CHECK(room.owner.last("configure").size.width == 420 && room.owner.last("configure").size.height == 310);
    room.follow();
    room.desktop.key(room.now, 1, true);
    CHECK(room.owner.last("configure").size.width == 400 && room.owner.last("configure").size.height == 300);
    room.follow();
    CHECK(room.at(room.window, 304, 291, 400, 300));
    room.desktop.take(999, false);
}

CASE("a window that fills one screen is pulled onto another and fills it when it is let go")
{
    Tiles room;
    room.desktop.setPlace(room.window, {300, 226});
    room.desktop.setState(room.window, FullScreen, true);
    room.follow();
    CHECK(room.at(room.window, 0, 0, 1000, 800));
    room.desktop.take(room.window, false);
    room.point(600, 300);
    room.press();
    room.release();
    CHECK(room.owner.count("press") == 1 && room.at(room.window, 0, 0, 1000, 800));

    room.desktop.addScreen({2, {1000, 0, 1200, 900}, 1, 60000});
    const size_t asked = room.owner.count("configure");
    room.desktop.take(room.window, false);
    room.point(700, 300);
    CHECK(room.at(room.window, 0, 0, 1000, 800));
    room.point(1500, 300);
    CHECK(room.at(room.window, 1000, 0, 1000, 800));
    room.desktop.key(room.now, 1, true);
    CHECK(room.at(room.window, 0, 0, 1000, 800) && room.owner.count("configure") == asked);

    room.desktop.take(room.window, false);
    room.point(1500, 300);
    room.press();
    room.release();
    CHECK(room.owner.count("press") == 1);
    CHECK(room.owner.last("configure").size.width == 1200 && room.owner.last("configure").size.height == 900);
    room.follow();
    CHECK(room.at(room.window, 1000, 0, 1200, 900));
    room.desktop.addScreen({3, {2200, 0, 600, 400}, 2, 60000});
    room.desktop.take(room.window, false);
    room.point(2500, 300);
    room.desktop.publish();
    room.follow();
    CHECK(room.at(room.window, 2200, 0, 1200, 900));
    room.press();
    room.release();
    room.follow();
    CHECK(room.at(room.window, 2200, 0, 600, 400));
    room.desktop.setState(room.window, FullScreen, false);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("a window moved without a button hears that the pointer is over it, and nothing more until the end")
{
    Tiles room;
    room.desktop.setPlace(room.window, {300, 226});
    room.point(20, 700);
    room.desktop.take(room.window, false);
    room.owner.told.clear();
    room.desktop.key(room.now, 106, true);
    CHECK(room.owner.list() == "enter" && room.owner.last("enter").at.x == 208);
    room.desktop.key(room.now, 106, true);
    room.point(560, 440);
    room.desktop.pointerAxis(room.now, false, 15, 120, 0);
    CHECK(room.owner.list() == "enter");
    room.desktop.key(room.now, 28, true);
    CHECK(room.owner.list() == "enter");
    room.point(561, 440);
    CHECK(room.owner.list() == "enter, motion");

    room.desktop.take(room.window, false);
    room.owner.told.clear();
    room.press();
    CHECK(room.owner.list() == "enter");
    room.point(600, 440);
    room.release();
    CHECK(room.owner.list() == "enter");
}

CASE("a menu of the desk takes the keys and gives them back, and the window stays the active one")
{
    Tiles room;
    Owner desk;
    const LayerId root = room.layer(0, 0, 1, 1);
    const WindowId base = room.desktop.open(desk, 1, root, WindowKind::Docked);
    room.desktop.setManner(base, WindowType::Normal, Aside);
    room.desktop.setDock(base, {.edges = LeftEdge | TopEdge, .size = {1, 1}, .reserve = -1});
    room.obey(desk, base);
    const auto open = [&](uint32_t object, WindowId parent) {
        const LayerId layer = room.layer(0, 0, 100, 80);
        const WindowId menu = room.desktop.open(desk, object, layer, WindowKind::Popup);
        Placement placement;
        placement.beside = {200, 200, 1, 1};
        placement.size = {100, 80};
        CHECK(room.desktop.setPopup(menu, parent, placement, true));
        room.obey(desk, menu);
        return menu;
    };
    room.desktop.key(room.now, 30, true);
    CHECK(room.desktop.focused() == room.window && room.owner.count("key down") == 1);
    room.desktop.key(room.now, 56, true);
    const uint32_t active = room.owner.last("configure").states & Focused;
    const WindowId menu = open(2, base);
    CHECK(room.desktop.focused() == room.window && room.owner.count("blur") == 1);
    CHECK(active && room.owner.last("configure").states & Focused);
    CHECK(desk.last("focus").target == 2);
    room.desktop.key(room.now, 30, false);
    CHECK(room.owner.count("key up") == 0 && desk.count("key up") == 0);
    room.desktop.key(room.now, 108, true);
    room.desktop.key(room.now, 108, false);
    CHECK(desk.count("key down") == 1 && desk.count("key up") == 1 && room.owner.count("key down") == 2);
    const WindowId more = open(3, menu);
    CHECK(desk.last("focus").target == 3);
    room.desktop.key(room.now, 1, true);
    room.desktop.closeWindow(more);
    CHECK(desk.last("focus").target == 2);
    CHECK(room.owner.count("focus") == 1);
    room.desktop.closeWindow(menu);
    CHECK(room.owner.count("focus") == 2 && room.owner.last("focus").keys == std::vector<uint32_t>({1, 56}));
    room.desktop.key(room.now, 1, false);
    room.desktop.key(room.now, 56, false);
    CHECK(room.owner.count("key up") == 2 && desk.count("key up") == 1);
    room.desktop.key(room.now, 31, true);
    CHECK(room.owner.count("key down") == 3 && desk.count("key down") == 2);

    const WindowId last = open(4, base);
    CHECK(room.owner.count("blur") == 2 && desk.last("focus").target == 4);
    room.desktop.key(room.now, 32, true);
    room.desktop.ownerGone(desk);
    CHECK(room.owner.count("focus") == 3 && room.owner.last("focus").keys == std::vector<uint32_t>({31, 32}));
    CHECK(!room.desktop.place(last));
}

CASE("a listener hears shortcuts typed for others, but no text and nothing meant for a menu or the lock")
{
    constexpr uint32_t text = 30;
    constexpr uint32_t special = 67;
    constexpr uint32_t control = 29;
    constexpr uint32_t side = 0x113;
    Tiles room;
    Owner bridge;
    Owner stranger;
    room.desktop.setSpecialKeys([](uint32_t key) { return key == special || key == control; });
    const auto tap = [&](uint32_t key, uint32_t held = 0) {
        room.desktop.setModifiers({.depressed = held});
        for (const bool pressed : {true, false}) {
            room.desktop.key(room.now, key, pressed);
            room.desktop.setModifiers({.depressed = held});
        }
    };
    const auto heard = [&] {
        const size_t downs = bridge.count("hears down");
        CHECK(downs == bridge.count("hears up"));
        std::erase_if(bridge.told, [](const auto &one) { return one.what.starts_with("hears"); });
        return downs;
    };
    tap(special);
    room.desktop.overhear(bridge, Overhear::Combinations, false);
    room.desktop.overhear(stranger, Overhear::Everything, true);
    tap(text);
    CHECK(heard() == 0);
    tap(special);
    CHECK(heard() == 1 && room.owner.count("key down") == 3);
    for (const uint32_t held : {1u << 2, 1u << 3, 1u << 6}) {
        tap(text, held);
        CHECK(heard() == 1);
    }
    tap(text, 1);
    CHECK(heard() == 0);
    room.desktop.setModifiers({});
    room.desktop.key(room.now, control, true);
    CHECK(bridge.count("hears modifiers") == 0);
    room.desktop.setModifiers({.depressed = 1 << 2});
    CHECK(bridge.last("hears modifiers").code == 1 << 2);
    room.desktop.key(room.now, text, true);
    room.desktop.key(room.now, control, false);
    room.desktop.setModifiers({});
    CHECK(bridge.last("hears modifiers").code == 0 && bridge.count("hears up") == 1);
    room.desktop.key(room.now, text, false);
    room.desktop.setModifiers({});
    CHECK(heard() == 2);
    room.desktop.setModifiers({.depressed = 1 << 4});
    CHECK(bridge.count("hears modifiers") == 0);
    room.desktop.setModifiers({});

    room.desktop.overhear(bridge, Overhear::SpecialKeys, false);
    tap(text, 1 << 2);
    CHECK(heard() == 0);
    tap(special);
    CHECK(heard() == 1);
    room.desktop.overhear(bridge, Overhear::Everything, false);
    tap(text);
    CHECK(heard() == 1);

    room.desktop.key(room.now, special, true);
    room.desktop.overhear(bridge, Overhear::Nothing, true);
    room.desktop.key(room.now, special, false);
    CHECK(heard() == 1);
    tap(special);
    CHECK(heard() == 0);

    const auto click = [&](uint32_t button) {
        room.desktop.pointerButton(room.now, button, true);
        room.desktop.pointerButton(room.now, button, false);
    };
    room.point(500, 400);
    click(side);
    CHECK(bridge.count("hears press") == 0);
    room.desktop.overhear(bridge, Overhear::Combinations, true);
    const size_t clicks = room.owner.count("press");
    for (const uint32_t button : {0x110u, 0x111u, 0x112u}) {
        click(button);
    }
    CHECK(bridge.count("hears press") == 0);
    click(side);
    CHECK(bridge.count("hears press") == 1 && bridge.count("hears release") == 1 && room.owner.count("press") == clicks + 4);

    Owner lock;
    room.desktop.key(room.now, special, true);
    room.desktop.holdKeys(lock, KeyHold::Everything);
    tap(text, 1 << 2);
    CHECK(bridge.count("hears down") == 1);
    room.desktop.key(room.now, special, false);
    CHECK(heard() == 1);
    room.desktop.holdKeys(lock, KeyHold::None);

    const LayerId layer = room.layer(0, 0, 100, 80);
    const WindowId menu = room.desktop.open(room.owner, 9, layer, WindowKind::Popup);
    Placement placement;
    placement.beside = {200, 200, 1, 1};
    placement.size = {100, 80};
    CHECK(room.desktop.setPopup(menu, room.window, placement, true));
    room.obey(room.owner, menu);
    tap(special);
    CHECK(heard() == 0);
    room.desktop.closeWindow(menu);
    tap(special);
    CHECK(heard() == 1);

    room.desktop.key(room.now, special, true);
    room.desktop.ownerGone(bridge);
    room.desktop.key(room.now, special, false);
    room.desktop.setModifiers({.depressed = 1});
    CHECK(bridge.count("hears down") == 1 && bridge.count("hears up") == 0);
    room.desktop.overhear(stranger, Overhear::Everything, false);
    tap(text);
    CHECK(stranger.count("hears down") == 1);
}

CASE("a maximised window goes without its bar when that is set, and only then")
{
    Tiles room;
    Watched watch;
    room.desktop.watch(watch);
    const auto states = [&] {
        room.desktop.publish();
        return watch.known.at(room.window).states & (Framed | Undressed);
    };
    const Rect own = *room.desktop.place(room.window);
    room.desktop.setManners({.bareWhenLarge = true});
    CHECK(states() == Framed);
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    CHECK(states() == Undressed && *room.desktop.place(room.window) == (Rect{0, 0, 1000, 800}));
    room.desktop.setState(room.window, FullScreen, true);
    room.follow();
    room.desktop.setState(room.window, FullScreen, false);
    room.follow();
    CHECK(states() == Undressed);
    room.desktop.setState(room.window, Maximised, false);
    room.follow();
    CHECK(states() == Framed && *room.desktop.place(room.window) == own);
    room.desktop.setState(room.window, MaximisedAlong, true);
    room.follow();
    CHECK(states() == Framed);
    room.desktop.setState(room.window, MaximisedAlong, false);
    room.follow();
    room.desktop.setTile(room.window, LeftEdge);
    room.follow();
    CHECK(states() == Framed);

    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    CHECK(states() == Undressed);
    room.desktop.setManners({});
    room.follow();
    CHECK(states() == Framed && *room.desktop.place(room.window) == (Rect{0, 48, 1000, 752}));
    room.desktop.unwatch(watch);
}

CASE("windows stay where they are when moving them is switched off, and still change their size")
{
    Tiles room;
    Watched watch;
    room.desktop.watch(watch);
    const auto fixed = [&] {
        room.desktop.publish();
        return (watch.known.at(room.window).states & NotMovable) != 0;
    };
    CHECK(!fixed());
    room.desktop.setManners({.movable = false});
    CHECK(fixed());
    room.point(500, 240);
    room.press();
    CHECK(!room.desktop.beginMove(room.framer, room.window, room.framer.last("press").serial));
    room.release();
    room.desktop.setManners({});
    CHECK(!fixed());
    room.grabBar();
    room.release();
    room.desktop.unwatch(watch);
}

CASE("a window loses its bar on demand and gets it back")
{
    Tiles room;
    Watched watch;
    room.desktop.watch(watch);
    const auto states = [&] {
        room.desktop.publish();
        return watch.known.at(room.window).states;
    };
    const std::optional<Rect> before = room.desktop.place(room.window);
    CHECK((states() & (Framed | Undressed)) == Framed);
    room.desktop.setBare(room.window, true);
    room.follow();
    CHECK((states() & (Framed | Undressed)) == Undressed);
    const std::optional<Rect> bare = room.desktop.place(room.window);
    CHECK(before && bare && bare->y == before->y - 48 && bare->height == before->height + 48 && bare->width == before->width);
    room.desktop.setBare(room.window, false);
    room.follow();
    CHECK((states() & (Framed | Undressed)) == Framed && *room.desktop.place(room.window) == *before);
    room.desktop.unwatch(watch);
}

CASE("halves are halves of the screen, not of the room the panels leave, and stand on whole units")
{
    Tiles room;
    kengine::Screen screen{1, {0, 0, 1829, 1029}, 1.05f, 60000};
    screen.whole = {1828.5714f, 1028.5714f};
    room.desktop.addScreen(screen);
    Owner shell;
    const LayerId root = room.layer(0, 0, 1829, 56);
    const WindowId panel = room.desktop.open(shell, 9, root, WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 56}, .reserve = 56});
    room.obey(shell, panel);
    room.desktop.pushTile(room.window, RightEdge);
    room.follow();
    CHECK(room.at(room.window, 914, 48, 914.2857f, 924.7619f));
    room.desktop.pushTile(room.window, BottomEdge);
    room.follow();
    CHECK(room.at(room.window, 914, 562, 914.2857f, 411.4286f));
    room.desktop.pushTile(room.window, TopEdge);
    room.desktop.pushTile(room.window, TopEdge);
    room.follow();
    CHECK(room.at(room.window, 914, 48, 914.2857f, 465.7143f));
}

CASE("a window pushed against the side of its screen goes on to the next screen")
{
    Tiles room;
    room.desktop.addScreen({2, {1000, 100, 800, 600}, 1, 60000});
    room.desktop.addScreen({3, {1800, 0, 800, 600}, 1, 60000});
    room.desktop.pushTile(room.window, RightEdge);
    room.follow();
    CHECK(room.at(room.window, 500, 48, 500, 752));
    room.desktop.pushTile(room.window, RightEdge);
    room.follow();
    CHECK(room.at(room.window, 1000, 148, 400, 552) && (room.owner.last("configure").states & anyTile) == (TiledLeft | TiledTop | TiledBottom));
    room.desktop.pushTile(room.window, LeftEdge);
    room.follow();
    CHECK(room.at(room.window, 500, 48, 500, 752));
    room.desktop.pushTile(room.window, TopEdge);
    room.desktop.pushTile(room.window, TopEdge);
    room.follow();
    CHECK(room.at(room.window, 500, 48, 500, 352));
}

CASE("the border between two halves moves both windows")
{
    Tiles room;
    Owner other;
    const LayerId root = room.layer(0, 0, 200, 200);
    const WindowId second = room.framed(other, root);
    room.FramedRoom::bar(second);
    room.obey(other, second);
    const auto follow = [&] {
        room.follow();
        room.size(root, other.last("configure").size.width, other.last("configure").size.height);
        room.obey(other, second);
    };
    room.desktop.setTile(room.window, LeftEdge | TopEdge | BottomEdge);
    room.desktop.setTile(second, RightEdge | TopEdge | BottomEdge);
    follow();
    CHECK(room.at(second, 500, 48, 500, 752));
    room.desktop.setModifiers({1 << 6, 0, 0, 0});
    room.point(490, 400);
    room.desktop.pointerButton(room.now, 0x111, true);
    room.point(590, 400);
    follow();
    follow();
    room.desktop.pointerButton(room.now, 0x111, false);
    follow();
    CHECK(room.at(room.window, 0, 48, 600, 752));
    CHECK(room.at(second, 600, 48, 400, 752));
    room.point(400, 400);
    room.desktop.pointerButton(room.now, 0x111, true);
    room.point(9, 400);
    room.desktop.pointerButton(room.now, 0x111, false);
    follow();
    CHECK(room.owner.last("configure").size.width >= 150);
    room.desktop.setTile(room.window, 0);
    room.desktop.setTile(second, 0);
    follow();
    room.desktop.setTile(second, LeftEdge | TopEdge | BottomEdge);
    CHECK(other.last("configure").size.width == 500);
}

CASE("a window pulled to an edge shows an outline and takes that place")
{
    Tiles room;
    Watched watcher;
    room.desktop.watch(watcher);
    room.grabBar();
    CHECK(watcher.outline.first == 0);
    room.point(15, 400);
    room.desktop.publish();
    CHECK(watcher.outline == std::pair(room.window, Rect{0, 0, 500, 800}));
    CHECK(watcher.known[room.window].states & Moving);
    Owner desk;
    const LayerId drawn = room.layer(0, 0, 1000, 800);
    const WindowId picture = room.desktop.open(desk, 9, drawn, WindowKind::Docked);
    room.desktop.setHints(picture, Bare | Outline);
    room.desktop.setLevel(picture, NormalLevel);
    room.desktop.setDock(picture, {});
    room.obey(desk, picture);
    room.desktop.publish();
    CHECK(watcher.stack.size() >= 2 && watcher.stack.back() == room.window && *std::prev(watcher.stack.end(), 2) == picture);
    room.desktop.closeWindow(picture);
    room.point(15, 100);
    room.desktop.publish();
    CHECK(watcher.outline == std::pair(room.window, Rect{0, 0, 500, 400}));
    room.point(500, 3);
    room.desktop.publish();
    CHECK(watcher.outline == std::pair(room.window, Rect{0, 0, 1000, 800}));
    room.point(500, 300);
    room.desktop.publish();
    CHECK(watcher.outline.first == 0);
    room.point(995, 400);
    room.release();
    room.desktop.publish();
    CHECK(watcher.outline.first == 0);
    CHECK(!(watcher.known[room.window].states & Moving));
    room.follow();
    CHECK(room.at(room.window, 500, 48, 500, 752));
    room.desktop.setTile(room.window, 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
    CHECK((watcher.rooms[1] == Rect{0, 0, 1000, 800}));
    room.desktop.unwatch(watcher);
}

namespace
{
struct FreeTiles : Tiles {
    FreeTiles()
    {
        desktop.watch(watcher);
        divide(columns);
    }
    ~FreeTiles()
    {
        desktop.unwatch(watcher);
    }
    void divide(const std::vector<FreeTile> &tiles)
    {
        desktop.setFreeTiles(watcher, 1, tiles);
        desktop.publish();
    }
    void hold(uint32_t keys)
    {
        desktop.setModifiers({keys, 0, 0, 0});
        desktop.publish();
    }
    void go(float x, float y)
    {
        point(x, y);
        desktop.publish();
    }
    uint32_t states()
    {
        return owner.last("configure").states;
    }
    uint32_t tile()
    {
        desktop.publish();
        return watcher.known[window].tile;
    }
    bool stands(const Rect &frame)
    {
        follow();
        desktop.publish();
        return at(window, frame.x, frame.y + 48, frame.width, frame.height - 48);
    }

    static constexpr uint32_t shift = 1;
    static constexpr uint32_t meta = 1 << 6;
    const std::vector<FreeTile> columns{{11, {0, 0, 250, 800}, {4, 4, 2, 4}, RightEdge, 0}, {12, {250, 0, 500, 800}, {2, 4, 2, 4}, LeftEdge | RightEdge, 0},
                                        {13, {750, 0, 250, 800}, {2, 4, 4, 4}, LeftEdge, 0}};
    Watched watcher;
};
}

CASE("a window dropped with Shift held goes into the tile under the pointer")
{
    FreeTiles room;
    room.grabBar();
    room.go(600, 300);
    CHECK(room.watcher.outline.first == 0);
    room.hold(FreeTiles::shift);
    CHECK(room.watcher.outline == std::pair(room.window, Rect{252, 4, 496, 792}));
    room.go(15, 400);
    CHECK(room.watcher.outline == std::pair(room.window, Rect{4, 4, 244, 792}));
    room.hold(0);
    CHECK(room.watcher.outline == std::pair(room.window, Rect{0, 0, 500, 800}));
    room.go(600, 300);
    CHECK(room.watcher.outline.first == 0);
    room.hold(FreeTiles::shift);
    room.release();
    CHECK(room.states() & TiledFree && !(room.states() & anySide));
    CHECK(room.stands({252, 4, 496, 792}) && room.tile() == 12 && room.watcher.outline.first == 0);
    room.hold(0);
    room.desktop.setTile(room.window, 0);
    CHECK(!(room.states() & anyTile) && room.tile() == 0);
    room.follow();
    CHECK(room.at(room.window, 400, 334, 400, 300));
}

CASE("a window pulled out of its tile has its old size again, and Escape puts it back")
{
    FreeTiles room;
    room.desktop.putInTile(room.window, 11);
    CHECK(room.stands({4, 4, 244, 792}) && room.tile() == 11);
    room.point(100, 20);
    room.press();
    CHECK(room.desktop.beginMove(room.framer, room.window, room.framer.last("press").serial));
    room.go(500, 400);
    CHECK(room.owner.last("configure").size.width == 400 && !(room.states() & anyTile) && room.tile() == 0);
    room.follow();
    room.desktop.key(room.now, 1, true);
    room.desktop.key(room.now, 1, false);
    CHECK(room.stands({4, 4, 244, 792}) && room.tile() == 11);
    room.release();
    room.desktop.setTile(room.window, 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("without tiles Shift shows the whole room and leaves the window alone")
{
    FreeTiles room;
    room.divide({});
    room.grabBar();
    room.hold(FreeTiles::shift);
    room.go(600, 300);
    CHECK(room.watcher.outline == std::pair(room.window, Rect{0, 0, 1000, 800}));
    room.release();
    room.desktop.publish();
    CHECK(room.watcher.outline.first == 0 && room.tile() == 0 && !(room.watcher.known[room.window].states & (anyTile | Maximised)));
}

CASE("a window of a fixed size shows the tile but does not go into it")
{
    FreeTiles room;
    room.desktop.setLimits(room.window, {400, 300}, {400, 300});
    room.grabBar();
    room.hold(FreeTiles::shift);
    room.go(600, 300);
    CHECK(room.watcher.outline == std::pair(room.window, Rect{252, 4, 496, 792}));
    room.release();
    CHECK(room.tile() == 0);
}

CASE("an inner edge of a tiled window pulls the tile, an outer one frees the window")
{
    FreeTiles room;
    room.desktop.putInTile(room.window, 11);
    CHECK(room.stands({4, 4, 244, 792}));
    room.hold(FreeTiles::meta);
    room.point(240, 400);
    room.desktop.pointerButton(room.now, 0x111, true);
    CHECK(room.watcher.pulls.empty());
    room.go(300, 410);
    CHECK((room.watcher.pulls == decltype(room.watcher.pulls){{11, RightEdge, 300, 410}}));
    CHECK(room.owner.last("configure").size.width == 244 && room.states() & Resizing);
    room.follow();
    auto moved = room.columns;
    moved[0].area.width = 304;
    moved[1].area = {304, 0, 446, 800};
    room.divide(moved);
    CHECK(room.stands({4, 4, 298, 792}));
    room.desktop.pointerButton(room.now, 0x111, false);
    CHECK(room.tile() == 11 && !(room.states() & Resizing) && room.stands({4, 4, 298, 792}));
    room.watcher.pulls.clear();
    room.point(12, 400);
    room.desktop.pointerButton(room.now, 0x111, true);
    room.follow();
    room.go(32, 400);
    CHECK(room.watcher.pulls.empty() && room.tile() == 0 && !(room.states() & anyTile) && room.states() & Resizing);
    CHECK(room.stands({24, 4, 278, 792}));
    room.desktop.pointerButton(room.now, 0x111, false);
    CHECK(room.stands({24, 4, 278, 792}));
}

CASE("a window that takes less than its tile stays at the side it was last pulled away from")
{
    FreeTiles room;
    const auto takes = [&](float width) {
        const auto asked = room.owner.last("configure").size;
        room.size(room.root, width, asked.height);
        room.obey(room.owner, room.window);
    };
    room.desktop.putInTile(room.window, 13);
    takes(240);
    CHECK(room.at(room.window, 752, 52, 240, 744));
    room.hold(FreeTiles::meta);
    room.point(760, 400);
    room.desktop.pointerButton(room.now, 0x111, true);
    takes(244);
    room.go(700, 400);
    auto wider = room.columns;
    wider[1].area.width = 450;
    wider[2].area = {700, 0, 300, 800};
    room.divide(wider);
    takes(290);
    CHECK(room.at(room.window, 706, 52, 290, 744));
    room.desktop.pointerButton(room.now, 0x111, false);
    takes(290);
    CHECK(room.at(room.window, 706, 52, 290, 744));
    room.desktop.putInTile(room.window, 11);
    takes(240);
    CHECK(room.at(room.window, 8, 52, 240, 744));
}

CASE("the keys take a window out of its tile, or straight into a corner")
{
    FreeTiles room;
    room.desktop.putInTile(room.window, 12);
    room.follow();
    room.desktop.pushTile(room.window, LeftEdge);
    CHECK(!(room.states() & anyTile) && room.tile() == 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
    room.desktop.putInTile(room.window, 12);
    room.follow();
    room.desktop.pushTile(room.window, LeftEdge | TopEdge);
    CHECK((room.states() & anyTile) == (TiledLeft | TiledTop) && room.tile() == 0);
    CHECK(room.stands({0, 0, 500, 400}));
    room.desktop.putInTile(room.window, 13);
    CHECK((room.states() & anyTile) == TiledFree && room.stands({752, 4, 244, 792}));
    room.desktop.setTile(room.window, 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("a maximised window goes into a tile, and out of it to its own size")
{
    FreeTiles room;
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    room.desktop.putInTile(room.window, 999);
    CHECK(room.states() & Maximised);
    room.desktop.putInTile(room.window, 13);
    CHECK(!(room.states() & Maximised) && room.stands({752, 4, 244, 792}));
    room.desktop.setState(room.window, Maximised, true);
    room.follow();
    CHECK(room.at(room.window, 0, 48, 1000, 752) && !(room.states() & anyTile) && room.tile() == 0);
    room.desktop.putInTile(room.window, 13);
    room.follow();
    room.desktop.putInTile(room.window, 0);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("a window whose tile is gone takes the nearest one, or its own place when there is none")
{
    FreeTiles room;
    room.desktop.putInTile(room.window, 11);
    CHECK(room.stands({4, 4, 244, 792}));
    room.divide({{21, {0, 0, 1000, 400}, {}, BottomEdge, LeftEdge | TopEdge | RightEdge}, {22, {0, 400, 1000, 400}, {}, TopEdge, LeftEdge | BottomEdge | RightEdge}});
    CHECK(room.tile() == 22 && (room.states() & anySide) == (TiledLeft | TiledBottom | TiledRight));
    CHECK(room.stands({0, 400, 1000, 400}));
    Watched next;
    room.desktop.watch(next);
    room.desktop.setFreeTiles(next, 1, {{22, {0, 0, 500, 800}, {}, 0, 0}, {23, {500, 0, 500, 800}, {}, 0, 0}});
    room.desktop.publish();
    CHECK(room.tile() == 23 && room.stands({500, 0, 500, 800}));
    room.desktop.unwatch(next);
    room.divide({});
    CHECK(room.tile() == 0 && !(room.states() & anyTile));
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("the windows in the tiles of a screen that is taken away get their own places back")
{
    FreeTiles room;
    room.desktop.addScreen({2, {1000, 0, 800, 600}});
    room.desktop.setFreeTiles(room.watcher, 2, {{31, {1000, 0, 800, 600}, {}, 0, 0}});
    room.desktop.setFreeTiles(room.watcher, 3, {{41, {0, 0, 800, 600}, {}, 0, 0}});
    room.desktop.putInTile(room.window, 41);
    CHECK(room.tile() == 0);
    room.desktop.putInTile(room.window, 31);
    CHECK(room.stands({1000, 0, 800, 600}) && room.tile() == 31);
    room.desktop.removeScreen(2);
    CHECK(room.tile() == 0 && !(room.states() & anyTile));
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("half a screen lets its window go after a few points, and the window follows the pointer exactly")
{
    Tiles room;
    room.desktop.setTile(room.window, LeftEdge | TopEdge | BottomEdge);
    room.follow();
    room.point(250, 25);
    room.press();
    CHECK(room.desktop.beginMove(room.framer, room.window, room.framer.last("press").serial));
    room.point(259, 34);
    CHECK(room.owner.last("configure").size.width == 500);
    room.point(261, 25);
    CHECK(room.owner.last("configure").size.width == 400 && !(room.owner.last("configure").states & anyTile));
    room.follow();
    CHECK(room.at(room.window, 61, 25 - 348 / 32.0f + 48, 400, 300));
    room.point(400.25f, 300.5f);
    CHECK(room.at(room.window, 200.25f, 300.5f - 348 / 32.0f + 48, 400, 300));
    room.release();
}

CASE("escape ends a move where it began")
{
    Tiles room;
    room.grabBar();
    room.point(600, 340);
    CHECK(room.at(room.window, 400, 374, 400, 300));
    room.desktop.key(room.now, 1, true);
    room.desktop.key(room.now, 1, false);
    room.follow();
    CHECK(room.at(room.window, 300, 274, 400, 300));
    room.point(700, 440);
    CHECK(room.at(room.window, 300, 274, 400, 300));
}

CASE("moving windows stick to the screen and to each other, and stay within reach")
{
    Tiles room;
    Owner other;
    const WindowId second = room.framed(other, room.layer(0, 0, 100, 100));
    room.FramedRoom::bar(second);
    room.obey(other, second);
    CHECK(room.at(second, 450, 374, 100, 100));
    room.desktop.setPlace(second, {60, 48});
    room.grabBar();
    room.point(500 - 291, 240);
    CHECK(room.at(room.window, 0, 274, 400, 300));
    room.point(500 - 289, 240);
    CHECK(room.at(room.window, 11, 274, 400, 300));
    room.point(500, 5);
    CHECK(room.at(room.window, 300, 48, 400, 300));
    room.point(500, 790);
    CHECK(room.at(room.window, 300, 800, 400, 300));
    room.point(999, 400);
    CHECK(room.at(room.window, 799, 434, 400, 300));
    room.release();
}

namespace
{
Ornament ornament()
{
    Ornament result;
    result.on = true;
    result.looks = {{12, 1, {1, 1, 1, 0.1f}, 40, {0, 0, 0, 0.25f}}, {12, 1, {1, 1, 1, 0.2f}, 60, {0, 0, 0, 0.5f}}};
    result.blend = 250000000;
    result.excluded = {"special"};
    return result;
}

struct Dressed : Room {
    Dressed()
    {
        desktop.setOrnament(ornament());
    }
    std::optional<Body> body(LayerId root)
    {
        desktop.publish();
        const Frame frame = desktop.scene().frame({{0, 0, 1000, 800}, 1}, now);
        for (const Item &item : frame.items) {
            if (item.layer == root) {
                return item.body < 0 ? std::nullopt : std::optional(frame.bodies[item.body]);
            }
        }
        check::fail(__FILE__, __LINE__, "the window is not drawn");
        return std::nullopt;
    }
    float light(LayerId root)
    {
        const std::optional<Body> found = body(root);
        return found ? found->look.lineColor.alpha : -1;
    }
};
}

CASE("the light of a window follows the focus in a quarter of a second")
{
    Dressed room;
    Owner owner;
    const LayerId first = room.layer(0, 0, 300, 200);
    const WindowId one = room.window(owner, first, 1);
    NEAR(room.light(first), 0.2, 1e-5);
    const LayerId second = room.layer(0, 0, 310, 210);
    room.window(owner, second, 2);
    NEAR(room.light(second), 0.2, 1e-5);
    NEAR(room.light(first), 0.2, 1e-5);
    room.now += 125000000;
    NEAR(room.light(first), 0.15, 1e-4);
    room.now += 125000000;
    NEAR(room.light(first), 0.1, 1e-4);
    const std::optional<Body> body = room.body(first);
    const std::optional<Rect> place = room.desktop.place(one);
    CHECK(body && place && body->rect == *place);
    room.desktop.activate(one);
    CHECK(room.light(first) < 0.11f);
    room.now += 250000000;
    NEAR(room.light(first), 0.2, 1e-4);
    NEAR(room.light(second), 0.1, 1e-4);
}

struct Locked : Room {
    Locked()
    {
        desktop.addScreen({2, {1000, 0, 800, 600}, 1, 60000});
        desktop.watchLock([](uint32_t) { });
        first = window(owner, layer(0, 0, 300, 200), 1);
        older = window(owner, layer(0, 0, 310, 210), 2);
        second = window(owner, layer(0, 0, 320, 220), 3);
        desktop.setPlace(first, {100, 100});
        desktop.setPlace(older, {1100, 100});
        desktop.setPlace(second, {1200, 200});
    }
    void lock(bool both = true)
    {
        desktop.beginLock();
        desktop.setGreeter(9);
        greeter.told.clear();
        cover(1, {0, 0, 1000, 800});
        if (both) {
            cover(2, {1000, 0, 800, 600});
        }
    }
    void cover(uint32_t object, const Rect &area)
    {
        const LayerId id = LayerId{9} << 32 | ++layers;
        desktop.scene().create(id);
        desktop.scene().apply({SetProperty{id, Property::Width, area.width}, SetProperty{id, Property::Height, area.height}, SetColor{id, {1, 1, 1, 1}}}, now);
        covers.push_back(desktop.open(greeter, object, id, WindowKind::Docked));
        desktop.setLevel(covers.back(), OverlayLevel);
        desktop.setKeys(covers.back(), Keys::Always);
        desktop.setDock(covers.back(), {.output = object, .edges = allEdges, .reserve = -1});
        obey(greeter, covers.back());
        CHECK(at(covers.back(), area.x, area.y, area.width, area.height));
    }
    uint32_t unlock()
    {
        owner.told.clear();
        desktop.endLock();
        for (const WindowId id : covers) {
            desktop.closeWindow(id);
        }
        covers.clear();
        return static_cast<uint32_t>(owner.last("focus").target);
    }

    Owner owner;
    Owner greeter;
    WindowId first = 0;
    WindowId older = 0;
    WindowId second = 0;
    std::vector<WindowId> covers;
};

CASE("after the lock the keys go to the screen whose lock window had them last")
{
    Locked room;
    room.point(500, 500);
    room.desktop.activate(room.first);
    room.lock();
    CHECK(room.greeter.last("focus").target == 2);
    CHECK(room.unlock() == 3);
    room.desktop.activate(room.first);
    room.lock();
    room.point(505, 505);
    CHECK(room.greeter.last("focus").target == 1 && room.greeter.count("focus") == 3);
    room.point(510, 510);
    CHECK(room.greeter.count("focus") == 3);
    CHECK(room.unlock() == 1);
    room.desktop.activate(room.first);
    room.lock();
    room.point(505, 505);
    room.point(1500, 300);
    CHECK(room.greeter.last("focus").target == 2);
    CHECK(room.unlock() == 3);
    room.desktop.activate(room.older);
    room.desktop.activate(room.first);
    room.lock();
    CHECK(room.unlock() == 2);
}

CASE("after the lock the last window gets the keys back when the screens share them or only one was covered")
{
    Locked room;
    room.point(1500, 300);
    room.desktop.activate(room.first);
    room.lock(false);
    CHECK(room.unlock() == 1);
    Manners manners;
    manners.screensApart = false;
    room.desktop.setManners(manners);
    room.desktop.activate(room.first);
    room.lock();
    CHECK(room.greeter.last("focus").target == 2);
    CHECK(room.unlock() == 1);
}

CASE("the lock ends showing the desktop")
{
    Locked room;
    room.point(500, 500);
    room.desktop.activate(room.first);
    Watched watched;
    room.desktop.watch(watched);
    room.desktop.showDesktop(true);
    room.desktop.publish();
    CHECK(watched.desktop);
    room.lock();
    room.desktop.publish();
    CHECK(!watched.desktop && room.greeter.last("focus").target == 2);
    CHECK(room.unlock() == 3);
    room.desktop.unwatch(watched);
}

CASE("the pointer over a panel above the lock screen takes no keys from it")
{
    Locked room;
    room.point(500, 500);
    const LayerId panel = room.layer(0, 0, 200, 40);
    CHECK(room.desktop.allowLockOverlay(panel));
    room.lock();
    room.desktop.setPlace(room.window(room.owner, panel, 4), {1100, 500});
    room.point(1500, 300);
    room.owner.told.clear();
    room.point(1150, 520);
    CHECK(room.owner.count("enter") == 1 && room.owner.count("focus") == 0);
}

CASE("the lock screen reaches into the corners of the screen")
{
    Dressed room;
    Owner owner;
    const LayerId before = room.layer(0, 0, 300, 200);
    room.window(owner, before, 1);
    CHECK(room.body(before));
    room.desktop.beginLock();
    room.desktop.setGreeter(7);
    const LayerId greeter = room.layer(0, 0, 900, 700);
    room.window(owner, greeter, 2);
    CHECK(!room.body(greeter));
}

CASE("a menu ends where its rectangle ends on the screen")
{
    Room room;
    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 700, 500));
    const WindowId menu = room.desktop.open(owner, 2, room.layer(0, 0, 295, 218), WindowKind::Popup);
    CHECK(room.desktop.setPopup(menu, window, {{204, 8, 0, 0}, 0, RightEdge | BottomEdge, {}, 0, {295, 218}}, true));
    room.obey(owner, menu);
    CHECK(room.at(menu, 354, 158, 295, 218));
    const Frame frame = room.desktop.scene().frame({{0, 0, 1000, 800}, 1.05f}, room.now);
    CHECK(frame.clips.size() == 1 && (frame.clips[0].rect == Rect{372, 166, 309, 229}));
}

CASE("the shape of a window counts with whole units, except when its size is in pixels")
{
    Dressed room;
    kengine::Screen screen{1, {0, 0, 1829, 1029}, 1.05f, 60000};
    screen.whole = {1828.5714f, 1028.5714f};
    room.desktop.addScreen(screen);
    Owner owner;
    const LayerId root = room.layer(0, 0, 933 / 1.05f, 451.5f / 1.05f);
    const WindowId window = room.window(owner, root, 1);
    room.desktop.setPlace(window, {40, 20});
    const auto shape = [&] {
        room.body(root);
        const Frame frame = room.desktop.scene().frame({{0, 0, 1920, 1080}, 1.05f}, room.now);
        return frame.bodies.at(0).rect;
    };
    const Rect counted = shape();
    NEAR(counted.x, 42, 0.001);
    NEAR(counted.width, 933 * 933 / 933.45, 0.01);
    NEAR(counted.height, 452, 0.001);
    room.desktop.setManner(window, WindowType::Normal, Exact);
    NEAR(shape().width, 933, 0.001);
}

CASE("the title bar of a window that counts in pixels has a whole number of them, and its shape is drawn for the full bar")
{
    Dressed room;
    kengine::Screen screen{1, {0, 0, 1829, 1029}, 1.05f, 60000};
    screen.whole = {1828.5714f, 1028.5714f};
    room.desktop.addScreen(screen);
    Owner owner;
    Owner framer;
    Watched watcher;
    room.desktop.offerFrames(framer, {{0, 48, 0, 0}, 8, 20});
    room.desktop.watch(watcher);
    const LayerId root = room.layer(0, 0, 67 / 1.05f, 52 / 1.05f);
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setFramed(window, true);
    room.desktop.setManner(window, WindowType::Normal, Exact);
    room.obey(owner, window);
    room.desktop.setPlace(window, {926 / 1.05f, 488 / 1.05f});
    const LayerId bar = room.layer(0, 0, 10, 10);
    CHECK(room.desktop.setFrame(framer, window, bar));
    CHECK(room.body(root));
    const Rect place = watcher.known.at(window).place;
    NEAR(place.height, 102 / 1.05, 0.001);
    const Frame frame = room.desktop.scene().frame({{0, 0, 1920, 1080}, 1.05f}, room.now);
    const Rect shape = frame.bodies.at(0).rect;
    NEAR(shape.y, 488, 0.001);
    NEAR(shape.width, 67, 0.001);
    NEAR(shape.height, 102 * 102 / 102.4, 0.001);

    room.desktop.setManner(window, WindowType::Normal, 0);
    room.desktop.setState(window, Maximised, true);
    room.obey(owner, window);
    room.desktop.setState(window, Maximised, false);
    room.obey(owner, window);
    room.desktop.publish();
    NEAR(watcher.known.at(window).place.height, 52 / 1.05 + 48, 0.001);
    room.desktop.unwatch(watcher);
}

CASE("a window without frame around it has no look when it is large, in a row or special")
{
    Dressed room;
    Owner owner;
    const LayerId first = room.layer(0, 0, 300, 200);
    const WindowId one = room.window(owner, first, 1);
    CHECK(room.body(first));
    for (const uint32_t state : {uint32_t{Maximised}, uint32_t{FullScreen}}) {
        room.desktop.setState(one, state, true);
        room.size(first, 1000, 800);
        room.obey(owner, one);
        CHECK(!room.body(first));
        room.desktop.setState(one, state, false);
        room.size(first, 300, 200);
        room.obey(owner, one);
        CHECK(room.body(first));
    }

    const LayerId second = room.layer(0, 0, 500, 800);
    const WindowId two = room.window(owner, second, 2);
    room.desktop.setPlace(two, {500, 0});
    CHECK(room.body(second));
    room.desktop.setPlace(one, {0, 0});
    room.size(first, 500, 800);
    CHECK(!room.body(first) && !room.body(second));
    room.desktop.setPlace(one, {0, 20});
    room.size(first, 480, 700);
    CHECK(room.body(first) && room.body(second));

    room.desktop.setHints(one, Bare);
    CHECK(!room.body(first) && room.body(second));

    const LayerId third = room.layer(0, 0, 200, 200);
    const WindowId three = room.desktop.open(owner, 3, third, WindowKind::Normal);
    room.desktop.setApp(three, "org.Special.app");
    room.obey(owner, three);
    CHECK(!room.body(third));
}

CASE("virtual desktops route frame content and input while retaining window capture")
{
    Room room;
    Owner firstOwner;
    Owner secondOwner;
    Owner childOwner;
    Owner panelOwner;
    Watched watcher;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 2, "one"));
    const auto firstRoot = room.layer(0, 0, 300, 200);
    const auto first = room.window(firstOwner, firstRoot);
    room.desktop.setPlace(first, {100, 100});
    const auto panel = room.window(panelOwner, room.layer(0, 0, 50, 100));
    room.desktop.setManner(panel, WindowType::Dock, 0);
    room.desktop.setKeys(panel, Keys::Never);
    room.desktop.switchDesktop("two");
    const auto secondRoot = room.layer(0, 0, 300, 200);
    const auto second = room.window(secondOwner, secondRoot);
    room.desktop.setPlace(second, {100, 100});
    const auto child = room.window(childOwner, room.layer(0, 0, 40, 40));
    room.desktop.setParent(child, first);
    room.desktop.watch(watcher);
    CHECK(watcher.known.at(first).desktops == std::vector<std::string>{"one"});
    CHECK(watcher.known.at(second).desktops == std::vector<std::string>{"two"});
    CHECK(watcher.known.at(child).desktops == std::vector<std::string>{"one"});
    CHECK(watcher.known.at(panel).desktops.empty());
    CHECK(room.desktop.focused() == second);
    room.point(150, 150);
    room.press();
    room.release();
    CHECK(firstOwner.count("press") == 0);
    CHECK(secondOwner.count("press") == 1);
    const auto frame = room.desktop.scene().frame({{0, 0, 1000, 800}, 1}, room.now);
    CHECK(std::ranges::none_of(frame.items, [&](const Item &item) { return item.layer == firstRoot; }));
    CHECK(std::ranges::any_of(frame.items, [&](const Item &item) { return item.layer == secondRoot; }));
    CHECK(room.desktop.portrait({.kind = StreamWish::Kind::Window, .window = first, .scale = 1}, room.now).has_value());
    room.desktop.activate(first);
    CHECK(room.desktop.focused() == first);
    room.press();
    room.release();
    CHECK(firstOwner.count("press") == 1);
    CHECK(secondOwner.count("press") == 1);
    room.desktop.setWindowDesktops(first, {"one", "three"});
    room.desktop.switchDesktop("three");
    CHECK(room.desktop.focused() == first);
    room.desktop.setWindowDesktops(first, {});
    room.desktop.switchDesktop("two");
    room.desktop.publish();
    CHECK(watcher.known.at(child).desktops.empty());
    CHECK(!room.desktop.configureDesktops({{"one", "One"}, {"one", "Duplicate"}}, 1, "one"));
    CHECK(room.desktop.configureDesktops({{"one", "One"}}, 1, "one"));
    room.desktop.publish();
    CHECK(watcher.known.at(second).desktops == std::vector<std::string>{"one"});
    room.desktop.unwatch(watcher);
}

CASE("dragging through an electric border moves the window and keeps the grab")
{
    Room room;
    Owner owner;
    Watched watcher;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    room.desktop.setDesktopEdges(1, false, 75000000, 350000000, 1);
    const auto window = room.window(owner, room.layer(0, 0, 200, 100));
    room.desktop.watch(watcher);
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 999);
    room.point(500, 410);
    room.press();
    CHECK(room.desktop.beginMove(window, owner.last("press").serial));
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 998);
    room.now += 74000000;
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 998);
    room.now += 1000000;
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 2);
    room.desktop.publish();
    CHECK(watcher.known.at(window).desktops == std::vector<std::string>{"two"});
    const auto before = room.desktop.place(window);
    room.point(250, 400);
    CHECK(room.desktop.place(window)->x > before->x);
    room.release();
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 999);
    room.desktop.unwatch(watcher);
}

CASE("screen edge reservations leave a corner offset and exclude shared sides")
{
    Room room;
    Watched watcher, other;
    room.desktop.watch(watcher);
    room.desktop.watch(other);
    room.desktop.addScreen({2, {1000, 0, 600, 800}, 2, 60000});
    room.desktop.setManners({.crossing = 0, .cornersHold = false});
    room.desktop.setDesktopEdges(0, false, 75000000, 350000000, 0);
    CHECK(room.desktop.setScreenEdges(watcher, 255, 0, 0, false, 40));
    CHECK(!room.desktop.setScreenEdges(other, 255, 0, 0, false, 40));
    room.point(1, 0);
    room.point(39, 0);
    room.point(999, 400);
    room.point(1000, 400);
    CHECK(watcher.edges.empty());
    room.point(0, 0);
    room.point(40, 0);
    room.desktop.pointerMoved(room.now, 1460, 0);
    CHECK(watcher.edges.size() == 3);
    CHECK(watcher.edges.at(0) == std::pair(7u, false));
    CHECK(watcher.edges.at(1) == std::pair(0u, false));
    CHECK(watcher.edges.at(2) == std::pair(0u, false));
    room.desktop.pointerMoved(room.now, 98, 0);
    CHECK(watcher.edges.size() == 3);
    room.desktop.pointerMoved(room.now, 1, 0);
    CHECK(watcher.edges.back() == std::pair(1u, false));
    CHECK(other.edges.empty());
    room.desktop.unwatch(watcher);
    room.point(0, 500);
    CHECK(watcher.edges.size() == 4);
    room.desktop.unwatch(other);
}

CASE("touch screen edges require an inward swipe and cancel when reservations change")
{
    Room room;
    Watched watcher;
    CHECK(room.desktop.setScreenEdges(watcher, 0, 1, 0, false, 40));
    const auto touch = [&](float x, float y) {
        room.desktop.touchDown(room.now, 1, x / 1000, y / 800);
    };
    const auto move = [&](float x, float y) {
        room.desktop.touchMoved(room.now, 1, x / 1000, y / 800);
    };
    const auto lift = [&] { room.desktop.touchUp(room.now, 1); };
    touch(30, 0);
    move(30, 80);
    lift();
    touch(300, 7);
    move(300, 50);
    lift();
    touch(300, 0);
    move(380, 60);
    lift();
    touch(300, 0);
    room.desktop.touchDown(room.now, 2, 0.5f, 0.5f);
    room.desktop.touchUp(room.now, 2);
    move(300, 100);
    lift();
    CHECK(watcher.edges.empty());
    touch(300, 7);
    move(300, 51);
    CHECK(watcher.edges.empty());
    lift();
    CHECK(watcher.edges.size() == 1);
    CHECK(watcher.edges.back() == std::pair(0u, true));
    touch(300, 0);
    CHECK(room.desktop.setScreenEdges(watcher, 0, 4, 0, false, 40));
    move(300, 100);
    lift();
    CHECK(watcher.edges.size() == 1);
    room.desktop.clearScreenEdges(watcher);
}

CASE("fullscreen edge settings allow shell actions and desktop switching while the panel stays hidden")
{
    Room room;
    Owner owner, panelOwner;
    Watched watcher;
    room.desktop.watch(watcher);
    const auto root = room.layer(0, 0, 200, 100);
    const auto window = room.window(owner, root);
    const auto panel = room.desktop.open(panelOwner, 1, room.layer(0, 0, 200, 15), WindowKind::Docked);
    room.desktop.setDock(panel, {.output = 1, .edges = TopEdge, .size = {200, 15}});
    room.obey(panelOwner, panel);
    room.desktop.setScreenEdge(panel, TopEdge);
    room.desktop.setState(window, FullScreen, true);
    room.size(root, 1000, 800);
    room.obey(owner, window);
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    room.desktop.setDesktopEdges(2, false, 75000000, 350000000, 0);
    CHECK(room.desktop.setScreenEdges(watcher, 1, 0, 0, false, 40));
    room.point(450, 0);
    room.point(1000, 400);
    CHECK(watcher.edges.empty());
    CHECK(watcher.current == "one");
    CHECK(room.desktop.setScreenEdges(watcher, 1, 0, 0, true, 40));
    room.desktop.setDesktopEdges(0, false, 75000000, 350000000, 0);
    room.point(100, 0);
    CHECK(watcher.edges.size() == 1);
    room.desktop.setDesktopEdges(2, false, 75000000, 350000000, 0);
    room.point(1000, 400);
    CHECK(watcher.current == "two");
    room.point(500, 5);
    CHECK(panelOwner.count("enter") == 0);
    room.desktop.unwatch(watcher);
}

CASE("desktops at the edges go before actions, corners keep theirs and a moved window triggers none")
{
    Room room;
    Owner owner;
    Watched watcher;
    room.desktop.watch(watcher);
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    CHECK(room.desktop.setScreenEdges(watcher, 255, 0, 0, false, 40));
    const auto again = [&] { room.now += 1000000000; };
    room.desktop.setDesktopEdges(2, false, 75000000, 350000000, 0);
    room.point(1000, 0);
    CHECK(watcher.edges.size() == 1);
    CHECK(watcher.edges.back() == std::pair(1u, false));
    CHECK(watcher.current == "one");
    again();
    room.point(0, 400);
    CHECK(watcher.edges.size() == 1);
    room.point(1000, 400);
    CHECK(watcher.edges.size() == 1);
    CHECK(watcher.current == "two");

    room.desktop.setDesktopEdges(0, false, 75000000, 350000000, 1);
    const auto window = room.window(owner, room.layer(0, 0, 200, 100));
    const auto held = room.desktop.place(window);
    room.point(held->x + 50, held->y + 50);
    room.press();
    CHECK(room.desktop.beginMove(window, owner.last("press").serial));
    again();
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 998);
    room.now += 75000000;
    room.point(1000, 400);
    CHECK(room.desktop.pointer().x == 999);
    CHECK(watcher.edges.size() == 1);
    room.release();
    again();
    room.point(500, 400);
    room.desktop.unwatch(watcher);
}

CASE("an action at the edge and a hidden panel at the same edge both come")
{
    Room room;
    Owner panelOwner;
    Watched watcher;
    room.desktop.watch(watcher);
    const auto panel = room.desktop.open(panelOwner, 1, room.layer(0, 0, 1000, 30), WindowKind::Docked);
    room.desktop.setDock(panel, {.output = 1, .edges = BottomEdge, .size = {1000, 30}});
    room.obey(panelOwner, panel);
    room.desktop.setScreenEdge(panel, BottomEdge);
    room.point(500, 790);
    CHECK(panelOwner.count("enter") == 0);
    room.desktop.setDesktopEdges(0, false, 75000000, 350000000, 0);
    CHECK(room.desktop.setScreenEdges(watcher, 1u << 4, 0, 0, false, 40));
    room.point(500, 800);
    CHECK(watcher.edges.size() == 1);
    CHECK(panelOwner.count("enter") == 1);
    room.desktop.unwatch(watcher);
}

CASE("electric borders rest under a full screen window and count every side on its own")
{
    Room room;
    Owner owner;
    Watched watcher;
    room.desktop.watch(watcher);
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 1, "two"));
    room.desktop.setDesktopEdges(2, false, 75000000, 350000000, 1);
    const auto push = [&](float x, float y = 400) {
        room.now += 75000000;
        room.point(x, y);
        return room.desktop.pointer().x;
    };
    CHECK(push(1000) == 998);
    CHECK(push(1000, 440) == 998);
    CHECK(push(1000, 440) == 2);
    CHECK(watcher.current == "three");
    CHECK(push(0) == 1);
    CHECK(push(0) == 997);
    CHECK(watcher.current == "two");
    CHECK(push(1000) == 999);
    room.now += 275000000;

    const auto root = room.layer(0, 0, 200, 100);
    const auto window = room.window(owner, root);
    room.desktop.setState(window, FullScreen, true);
    room.size(root, 1000, 800);
    room.obey(owner, window);
    CHECK(push(0) == 0);
    CHECK(push(0) == 0);
    CHECK(watcher.current == "two");
    room.desktop.setState(window, FullScreen, false);
    room.size(root, 200, 100);
    room.obey(owner, window);
    push(500);
    CHECK(push(0) == 1);
    CHECK(push(0) == 997);
    CHECK(watcher.current == "one");
    room.desktop.unwatch(watcher);
}

CASE("the picture of a window counts the place and the size of everything seen of it to the last digit")
{
    Room room;
    Owner owner;
    const auto root = room.layer(0, 0, 1829, 56);
    const auto window = room.window(owner, root);
    room.desktop.setPlace(window, {0, 973});
    const auto portrait = [&](float scale) {
        return room.desktop.portrait({.kind = StreamWish::Kind::Window, .window = window, .scale = scale}, room.now);
    };
    auto now = portrait(1.05f);
    CHECK(now && (now->shown == Rect{0, 0, 1829, 56}) && (now->size == Size{1829, 56}));
    CHECK(nearest(now->frame.room.width) == 1920 && nearest(now->frame.room.height) == 58);
    CHECK((now->sheet == Size{1920, 59}));
    CHECK(now->frame.items.size() == 1 && (now->frame.items.front().rect == Rect{0, 0, 1920, 59}));

    const auto shade = room.layer(-20.25f, -8, 1869.5f, 80.5f, root);
    now = portrait(1.05f);
    CHECK(now && (now->shown == Rect{-20.25f, -8, 1869.5f, 80.5f}) && (now->size == Size{1829, 56}));
    CHECK(nearest(now->frame.room.width) == 1963 && nearest(now->frame.room.height) == 85);
    CHECK((now->sheet == Size{1965, 85}));
    const auto of = [&](LayerId layer) {
        return std::ranges::find(now->frame.items, layer, &Item::layer)->rect;
    };
    CHECK(of(shade).x == 0 && of(shade).y == 1 && of(root).x == 21 && of(root).y == 9);

    now = portrait(1);
    CHECK((now->sheet == Size{1871, 81}) && nearest(now->frame.room.width) == 1869);
}

namespace
{
struct Sliding : Room {
    Sliding(std::vector<VirtualDesktopInfo> desktops, uint32_t rows)
    {
        CHECK(desktop.configureDesktops(std::move(desktops), rows, "one"));
    }
    WindowId on(LayerId root, const std::string &where, Point at)
    {
        const WindowId id = window(owner, root, ++number);
        desktop.setPlace(id, at);
        desktop.setWindowDesktops(id, {where});
        return id;
    }
    std::vector<int> across(LayerId root)
    {
        return places(root, &Rect::x);
    }
    std::vector<int> down(LayerId root)
    {
        return places(root, &Rect::y);
    }
    std::vector<int> places(LayerId root, float Rect::*side)
    {
        std::vector<int> all;
        const Frame frame = desktop.scene().frame({{0, 0, 1000, 800}, 1}, now);
        for (const Item &item : frame.items) {
            if (item.layer == root && !frame.seen(item, 1000, 800).empty()) {
                all.push_back(static_cast<int>(item.rect.*side));
            }
        }
        return all;
    }
    void pass(int milliseconds)
    {
        for (int step = 0; step < milliseconds; step += 10) {
            now += 10000000;
            desktop.advanceSlide(now);
        }
    }

    Owner owner;
    uint32_t number = 0;
};

using Places = std::vector<int>;
constexpr int stride = 1045;
}

CASE("a desktop slide follows the fingers and settles without moving docks or a captured window")
{
    Sliding room({{"one", "One"}, {"two", "Two"}}, 1);
    const LayerId left = room.layer(0, 0, 300, 200);
    const LayerId right = room.layer(0, 0, 300, 200);
    const LayerId dock = room.layer(0, 0, 300, 40);
    room.on(left, "one", {300, 100});
    const WindowId two = room.on(right, "two", {100, 100});
    const WindowId panel = room.window(room.owner, dock, 9);
    room.desktop.setManner(panel, WindowType::Dock, 0);
    room.desktop.setPlace(panel, {20, 20});
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.desktop.previewDesktop("two", {1, 0}, 0.25f);
    CHECK(room.across(left) == Places{300 - stride / 4});
    CHECK(room.across(dock) == Places{20});
    const auto portrait = room.desktop.portrait({.kind = StreamWish::Kind::Window, .window = two, .scale = 1}, room.now);
    CHECK(portrait && portrait->frame.items.size() == 1 && portrait->frame.items.front().rect.x == 0);
    room.desktop.previewDesktop("two", {1, 0}, 0.5f);
    CHECK(room.across(right) == Places{100 + stride / 2});
    room.desktop.switchDesktop("two");
    CHECK(room.across(right) == Places{100 + stride / 2});
    room.pass(100);
    const Places middle = room.across(right);
    CHECK(middle.size() == 1 && middle.front() > 200 && middle.front() < 500);
    CHECK(room.across(dock) == Places{20});
    room.pass(1500);
    CHECK(!room.desktop.advanceSlide(room.now));
    CHECK(room.across(right) == Places{100} && room.across(left).empty());
}

CASE("a desktop slide moves like a spring and starts with the first picture")
{
    Sliding room({{"one", "One"}, {"two", "Two"}}, 1);
    const LayerId right = room.layer(0, 0, 300, 200);
    room.on(right, "two", {0, 100});
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.desktop.switchDesktop("two");
    room.now += 400000000;
    CHECK(room.desktop.advanceSlide(room.now));
    CHECK(room.across(right).empty());
    const std::vector<std::pair<int, int>> known{{50, 859}, {50, 551}, {50, 323}, {50, 181}, {100, 54}, {200, 4}, {200, 0}};
    for (const auto &[wait, place] : known) {
        room.pass(wait);
        const Places seen = room.across(right);
        CHECK(seen.size() == 1 && std::abs(seen.front() - place) <= 1);
    }
    CHECK(room.desktop.advanceSlide(room.now));
    room.pass(100);
    CHECK(room.desktop.advanceSlide(room.now));
    room.pass(30);
    CHECK(!room.desktop.advanceSlide(room.now));
    room.desktop.setDesktopSlide(600, 45, 20, false);
    room.desktop.switchDesktop("one");
    room.desktop.advanceSlide(room.now);
    room.pass(100);
    const Places slow = room.across(right);
    CHECK(slow.size() == 1 && std::abs(slow.front() - (1045 - 719)) <= 1);
    room.desktop.setDesktopSlide(0, 45, 20, false);
    CHECK(room.across(right).empty());
}

CASE("switching again goes on from where the desktops are")
{
    Sliding room({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 1);
    const LayerId first = room.layer(0, 0, 900, 200);
    const LayerId second = room.layer(0, 0, 900, 200);
    const LayerId third = room.layer(0, 0, 900, 200);
    room.on(first, "one", {50, 100});
    room.on(second, "two", {50, 100});
    room.on(third, "three", {50, 100});
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.desktop.switchDesktop("two");
    room.desktop.advanceSlide(room.now);
    room.pass(100);
    const Places before = room.across(second);
    CHECK(before.size() == 1 && before.front() > 300);
    room.desktop.switchDesktop("three");
    CHECK(room.across(second) == before && room.across(third).empty());
    room.pass(20);
    CHECK(room.across(second).front() < before.front() - 100);
    int passed = 0;
    for (int step = 0; step < 30; ++step) {
        room.pass(10);
        const Places at = room.across(second);
        passed += !at.empty() && at.front() < 0 && !room.across(third).empty();
    }
    CHECK(passed > 3);
    room.pass(1500);
    CHECK(room.across(third) == Places{50} && room.across(second).empty() && room.across(first).empty());
    room.desktop.switchDesktop("one");
    room.desktop.advanceSlide(room.now);
    bool between = false;
    for (int step = 0; step < 40; ++step) {
        room.pass(10);
        between = between || !room.across(second).empty();
    }
    CHECK(between);
}

CASE("desktops go round only when the setting says so")
{
    for (const bool wraps : {false, true}) {
        Sliding room({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 1);
        const LayerId second = room.layer(0, 0, 900, 200);
        const LayerId third = room.layer(0, 0, 900, 200);
        room.on(second, "two", {50, 100});
        room.on(third, "three", {50, 100});
        room.desktop.setDesktopEdges(0, wraps, 75000000, 350000000, 1);
        room.desktop.setDesktopSlide(300, 45, 20, false);
        room.desktop.switchDesktop("three");
        room.desktop.advanceSlide(room.now);
        room.pass(100);
        CHECK(room.across(second).empty() == wraps);
        if (wraps) {
            CHECK(room.across(third).front() < 50);
        }
        room.pass(1500);
        CHECK(room.across(third) == Places{50});
        room.desktop.previewDesktop("one", {1, 0}, 0.25f);
        CHECK(room.across(third) == Places{wraps ? 50 - stride / 4 : 50});
        room.desktop.previewDesktop("", {}, 0);
        room.pass(1500);
        CHECK(room.across(third) == Places{50} && !room.desktop.advanceSlide(room.now));
    }
}

CASE("the wallpaper goes past with every desktop and rows slide up and down")
{
    Sliding room({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 2);
    const LayerId wall = room.layer(0, 0, 1000, 800);
    const WindowId wallpaper = room.window(room.owner, wall, 9);
    room.desktop.setManner(wallpaper, WindowType::Desktop, 0);
    room.desktop.setPlace(wallpaper, {0, 0});
    const LayerId wide = room.layer(0, 0, 900, 200);
    room.desktop.setWindowDesktops(room.on(wide, "one", {900, 300}), {"one", "three"});
    room.desktop.setDesktopSlide(300, 45, 20, true);
    room.desktop.previewDesktop("three", {0, 1}, 0.5f);
    CHECK((room.down(wall) == Places{-410, 410}) && (room.down(wide) == Places{-110, 710}));
    room.desktop.previewDesktop("two", {1, 0}, 0.5f);
    CHECK((room.across(wall) == Places{-522, 522}) && (room.across(wide) == Places{900 - 522}));
    const Frame frame = room.desktop.scene().frame({{0, 0, 1000, 800}, 1}, room.now);
    const auto cut = std::ranges::find(frame.items, wide, &Item::layer);
    CHECK(cut != frame.items.end() && nearest(frame.seen(*cut, 1000, 800).right()) <= 480);
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.desktop.previewDesktop("two", {1, 0}, 0.5f);
    CHECK(room.across(wall) == Places{0});
}

CASE("docks stay above full screen windows while the desktops slide")
{
    Sliding room({{"one", "One"}, {"two", "Two"}}, 1);
    const LayerId dock = room.layer(0, 0, 300, 40);
    const WindowId panel = room.window(room.owner, dock, 9);
    room.desktop.setManner(panel, WindowType::Dock, 0);
    room.desktop.setPlace(panel, {20, 20});
    const LayerId film = room.layer(0, 0, 1000, 800);
    const WindowId full = room.on(film, "one", {0, 0});
    room.desktop.setState(full, FullScreen, true);
    room.obey(room.owner, full);
    room.desktop.activate(full);
    room.desktop.setDesktopSlide(300, 45, 20, false);
    const auto top = [&] {
        LayerId last = 0;
        for (const Item &item : room.desktop.scene().frame({{0, 0, 1000, 800}, 1}, room.now).items) {
            last = item.layer == dock || item.layer == film ? item.layer : last;
        }
        return last;
    };
    CHECK(top() == film);
    room.desktop.switchDesktop("two");
    CHECK(top() == dock);
    room.desktop.advanceSlide(room.now);
    room.pass(100);
    CHECK(top() == dock && room.across(film).size() == 1);
    room.desktop.switchDesktop("one");
    room.pass(100);
    CHECK(top() == dock);
    room.pass(1500);
    CHECK(top() == film && room.across(film) == Places{0});
}

CASE("a window held by the mouse goes along to the other desktop")
{
    Sliding room({{"one", "One"}, {"two", "Two"}}, 1);
    const LayerId held = room.layer(0, 0, 300, 200);
    const LayerId left = room.layer(0, 0, 300, 200);
    room.on(left, "one", {600, 400});
    const WindowId id = room.on(held, "one", {100, 100});
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.point(150, 150);
    room.press();
    CHECK(room.desktop.beginMove(id, room.owner.last("press").serial));
    room.desktop.switchDesktop("two");
    room.desktop.advanceSlide(room.now);
    room.pass(100);
    CHECK(room.across(held) == Places{100} && room.across(left).front() < 500);
    room.point(170, 150);
    CHECK(room.across(held) == Places{120});
    room.release();
    room.pass(1500);
    CHECK(room.across(held) == Places{120} && room.across(left).empty());
}

namespace
{
struct Landing final : DragEndpoint {
    void enter(uint32_t offer, uint32_t, LayerId over, Point point, bool, uint32_t, std::string_view) override
    {
        number = offer;
        layer = over;
        at = point;
        ++enters;
    }
    void motion(Nanoseconds, Point point) override
    {
        at = point;
        ++motions;
    }
    void leave() override
    {
        layer = 0;
        ++leaves;
    }
    void drop(uint32_t) override
    {
        ++drops;
    }
    void offerAction(uint32_t, uint32_t) override { }
    void target(uint32_t, std::string_view) override { }
    void sourceAction(uint32_t, uint32_t) override { }
    void sourcePosition(uint32_t, Point, bool) override { }
    void transfer(uint32_t, std::string_view, kdp::UniqueFd) override { }
    void performed(uint32_t) override { }
    void finished(uint32_t) override { }
    void cancelled(uint32_t) override { }

    uint32_t number = 0;
    LayerId layer = 0;
    Point at;
    int enters = 0;
    int leaves = 0;
    int motions = 0;
    int drops = 0;
};

struct Dragging : FramedRoom {
    Dragging()
    {
        desktop.watch(watcher);
        from = framed(owner, source, 1);
        bar(from);
        to = framed(other, destination, 2);
        bar(to);
        desktop.setPlace(from, {20, 20});
        desktop.setPlace(to, {200, 120});
        desktop.dataDrag().connect(owner, left);
        desktop.dataDrag().connect(other, right);
        desktop.activate(from);
        point(60, 100);
        press();
        CHECK(desktop.dataDrag().start(owner, 1, owner.last("press").serial, source, 0, {}, 3, "text/plain", false));
        point(61, 100);
    }
    ~Dragging()
    {
        desktop.unwatch(watcher);
    }
    WindowId top()
    {
        desktop.publish();
        return watcher.stack.back();
    }

    Owner owner;
    Owner other;
    Landing left;
    Landing right;
    Watched watcher;
    LayerId source = layer(0, 0, 300, 200);
    LayerId middle = layer(100, 100, 100, 50, source);
    LayerId destination = layer(0, 0, 300, 200);
    WindowId from = 0;
    WindowId to = 0;
};
}

CASE("a drag stays with the window over its frame and its inner layers")
{
    Dragging room;
    const Rect place = *room.desktop.place(room.from);
    CHECK(room.left.layer == room.source && room.left.enters == 1);
    room.desktop.dataDrag().accept(room.owner, room.left.number, "text/plain");
    CHECK(room.desktop.dataDrag().cursor() != 15u);
    room.point(place.x + 50, place.y - 20);
    CHECK(room.left.layer == room.source && room.left.enters == 1 && room.left.leaves == 0);
    NEAR(room.left.at.x, 50, 0.01);
    NEAR(room.left.at.y, -20, 0.01);
    room.point(place.x - 5, place.y + 30);
    CHECK(room.left.leaves == 0);
    NEAR(room.left.at.x, -5, 0.01);
    room.point(place.x + 120, place.y + 110);
    CHECK(room.left.layer == room.source && room.left.enters == 1);
    NEAR(room.left.at.x, 120, 0.01);
    NEAR(room.left.at.y, 110, 0.01);
    room.point(900, 700);
    CHECK(room.left.layer == 0 && room.left.leaves == 1);
}

CASE("a drag reaches the next desktop through an electric border and a held button does not")
{
    Dragging room;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    room.desktop.setDesktopEdges(2, false, 75000000, 350000000, 0);
    room.point(1000, 700);
    CHECK(room.watcher.current == "two");
    CHECK(room.desktop.pointer().x == 2);
    room.release();
    room.now += 1000000000;
    room.point(500, 700);
    room.press();
    room.point(0, 700);
    CHECK(room.watcher.current == "two");
    room.release();
}

CASE("a drag focuses the window under it at once and raises it after a second of rest")
{
    Dragging room;
    CHECK(room.desktop.focused() == room.from);
    CHECK(room.top() == room.from);
    room.point(450, 300);
    CHECK(room.desktop.focused() == room.to);
    CHECK(room.right.layer == room.destination);
    room.now += 900000000;
    CHECK(room.top() == room.from);
    room.point(470, 300);
    room.now += 900000000;
    CHECK(room.top() == room.from);
    room.point(473, 303);
    room.now += 100000000;
    CHECK(room.top() == room.to);

    room.point(60, 200);
    CHECK(room.desktop.focused() == room.from);
    CHECK(room.top() == room.to);
    room.release();
    CHECK(room.top() == room.from);
}

CASE("a click on a window with a modal dialog goes to the dialog")
{
    Room room;
    Owner owner;
    const WindowId main = room.window(owner, room.layer(0, 0, 400, 300), 1);
    const WindowId other = room.window(owner, room.layer(0, 0, 200, 100), 2);
    room.desktop.setPlace(main, {0, 0});
    room.desktop.setPlace(other, {700, 600});
    const WindowId dialog = room.desktop.open(owner, 3, room.layer(0, 0, 100, 80), WindowKind::Normal);
    room.desktop.setParent(dialog, main);
    room.obey(owner, dialog);
    room.desktop.setPlace(dialog, {150, 100});
    const auto click = [&](float x, float y) {
        room.point(x, y);
        room.press();
        room.release();
    };
    click(20, 20);
    CHECK(room.desktop.focused() == main);
    room.desktop.setManner(dialog, WindowType::Normal, Modal);
    click(750, 650);
    CHECK(room.desktop.focused() == other);
    click(20, 20);
    CHECK(room.desktop.focused() == dialog);
    room.desktop.activate(other);
    room.desktop.activate(main);
    CHECK(room.desktop.focused() == dialog);
    room.desktop.closeWindow(dialog);
    room.desktop.activate(main);
    CHECK(room.desktop.focused() == main);
}

CASE("at a scale with a remainder a large window ends where the last pixel ends")
{
    constexpr float scale = 1.05f;
    constexpr float wide = 1920 / scale;
    constexpr float high = 1080 / scale;
    Room room;
    const Screen screen{.name = 1, .area = {0, 0, 1829, 1029}, .scale = scale, .whole = {wide, high}};
    room.desktop.addScreen(screen);
    CHECK((screen.exact() == Rect{0, 0, wide, high}));
    CHECK((Screen{.name = 2, .area = {5, 0, 100, 100}}.exact() == Rect{5, 0, 100, 100}));
    Owner shell;
    const WindowId panel = room.desktop.open(shell, 1, room.layer(0, 0, 1829, 56), WindowKind::Docked);
    room.desktop.setDock(panel, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 56}, .reserve = 56});
    CHECK(shell.last("configure").size.width == 1829);
    room.obey(shell, panel);
    CHECK(room.at(panel, 0, 973, 1829, 56));
    const Rect space = room.desktop.room(1);
    CHECK(space.x == 0 && space.y == 0 && std::abs(space.right() - wide) < 0.001f && space.height == 973);

    Owner owner;
    const LayerId root = room.layer(0, 0, 401, 300);
    const WindowId window = room.window(owner, root);
    CHECK(std::abs(room.desktop.place(window)->width - 421 / scale) < 0.001f);
    CHECK(room.desktop.place(window)->height * scale == 315);
    room.desktop.setState(window, Maximised, true);
    CHECK(std::lround(owner.last("configure").size.width) == 1829 && owner.last("configure").size.height == 973);
    room.size(root, 1829, 973);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 0, wide, 1022 / scale));
    room.desktop.setState(window, FullScreen, true);
    CHECK(std::abs(owner.last("configure").size.height - high) < 0.001f);
    room.size(root, 1829, 1029);
    room.obey(owner, window);
    CHECK(room.at(window, 0, 0, wide, high));

    Owner popup;
    const WindowId menu = room.desktop.open(popup, 9, room.layer(0, 0, 200, 100), WindowKind::Popup);
    CHECK(room.desktop.setPopup(menu, window, {{1800, 10, 0, 0}, 0, RightEdge | BottomEdge, {}, SlideX, {200, 100}}, true));
    CHECK(popup.last("placed").at.x == std::round(wide - 200) && popup.last("placed").at.y == 10);
    room.obey(popup, menu);
    CHECK(room.at(menu, wide - 200, 10, 200, 100));
}

namespace
{
struct Wall : Room {
    Wall()
    {
        desktop.addScreen({2, {1000, 0, 500, 400}, 1, 60000});
        desktop.addScreen({3, {0, 800, 1000, 800}, 1, 60000});
    }
    void to(float x, float y)
    {
        desktop.pointerMoved(now, x - desktop.pointer().x, y - desktop.pointer().y);
    }
    void follow(Owner &owner, LayerId root, WindowId window)
    {
        const auto asked = owner.last("configure").size;
        size(root, asked.width, asked.height);
        obey(owner, window);
    }
};

constexpr uint32_t next = 5, previous = 6, left = 9, right = 10, up = 11, down = 12, number = 32, switching = 64;
}

CASE("a window goes to the screen on each side and keeps its place relative to the middle")
{
    Wall room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    const WindowId window = room.window(owner, root);
    CHECK(room.at(window, 400, 300, 200, 200));
    const auto goes = [&](uint32_t command, float x, float y) {
        room.desktop.shortcutWindowCommand(window, command);
        room.follow(owner, root, window);
        return room.at(window, x, y, 200, 200);
    };
    CHECK(goes(right, 1150, 100) && goes(left, 400, 300) && goes(down, 400, 1100) && goes(up, 400, 300));
    CHECK(goes(number + 2, 400, 1100) && goes(number, 400, 300) && goes(number + 3, 400, 300));
    CHECK(goes(next, 1150, 100) && goes(next, 400, 1100) && goes(next, 400, 300) && goes(previous, 400, 1100) && goes(previous, 1150, 100));
    CHECK(goes(right, 400, 300) && goes(left, 1150, 100) && goes(up, 1150, 100));

    room.desktop.shortcutWindowCommand(window, left);
    room.desktop.setPlace(window, {0, 0});
    CHECK(goes(right, 1000, 0));
    CHECK(goes(left, 100, 100));
    room.desktop.setPlace(window, {-50, 10});
    CHECK(goes(right, 925, -45));
}

CASE("a maximised window fills the other screen and its dialog follows")
{
    Wall room;
    Owner owner;
    Owner child;
    const LayerId root = room.layer(0, 0, 600, 200);
    const WindowId window = room.window(owner, root);
    const LayerId leaf = room.layer(0, 0, 100, 100);
    const WindowId dialog = room.desktop.open(child, 2, leaf, WindowKind::Normal);
    room.desktop.setParent(dialog, window);
    room.obey(child, dialog);
    CHECK(room.at(dialog, 450, 350, 100, 100));
    room.desktop.setState(window, Maximised, true);
    room.follow(owner, root, window);
    CHECK(room.at(window, 0, 0, 1000, 800));
    room.desktop.shortcutWindowCommand(window, right);
    room.follow(owner, root, window);
    CHECK(room.at(window, 1000, 0, 500, 400) && owner.last("configure").states & Maximised);
    CHECK(room.at(dialog, 1200, 150, 100, 100));
    room.desktop.setState(window, Maximised, false);
    room.follow(owner, root, window);
    CHECK(room.at(window, 1000, 100, 500, 200));
}

CASE("new windows open on the active screen: under the pointer, the finger, the focus or as chosen")
{
    Wall room;
    Watched watcher;
    room.desktop.watch(watcher);
    Owner owner;
    std::vector<WindowId> windows;
    const auto opens = [&] {
        windows.push_back(room.window(owner, room.layer(0, 0, 100, 100), static_cast<uint32_t>(windows.size()) + 1));
        const Rect place = *room.desktop.place(windows.back());
        return place.x >= 1000 ? 2 : place.y >= 800 ? 3 : 1;
    };
    CHECK(room.desktop.activeScreen() == 1 && opens() == 1);
    room.to(1200, 100);
    CHECK(room.desktop.activeScreen() == 2 && opens() == 2);
    room.desktop.activate(windows[0], true);
    CHECK(room.desktop.focused() == windows[0] && room.desktop.activeScreen() == 1 && opens() == 1);
    room.to(1210, 100);
    CHECK(room.desktop.activeScreen() == 2);
    const WindowId focused = room.desktop.focused();
    room.desktop.shortcutWindowCommand(0, switching + left);
    CHECK(room.desktop.activeScreen() == 1 && room.desktop.focused() == focused && room.desktop.pointer().x == 1210);
    room.desktop.shortcutWindowCommand(0, switching + number + 2);
    CHECK(room.desktop.activeScreen() == 3 && opens() == 3);
    room.desktop.shortcutWindowCommand(0, switching + number + 5);
    CHECK(room.desktop.activeScreen() == 3);
    room.desktop.publish();
    CHECK(watcher.active == 3);
    room.desktop.touchDown(room.now, 0, 0.5f, 0.5f);
    CHECK(room.desktop.activeScreen() == 1);
    room.desktop.publish();
    CHECK(watcher.active == 1);
    room.desktop.shortcutWindowCommand(windows[0], right);
    CHECK(room.desktop.activeScreen() == 1);
    room.desktop.shortcutWindowCommand(room.desktop.focused(), next);
    CHECK(room.desktop.activeScreen() == 2);

    Owner shell;
    room.to(1200, 100);
    const WindowId bar = room.desktop.open(shell, 1, room.layer(0, 0, 500, 40), WindowKind::Docked);
    room.desktop.setDock(bar, {.edges = LeftEdge | RightEdge | TopEdge, .size = {0, 40}, .reserve = 40});
    room.obey(shell, bar);
    CHECK(room.at(bar, 1000, 0, 500, 40));
    room.to(100, 100);
    room.desktop.setDock(bar, {.edges = LeftEdge | RightEdge | BottomEdge, .size = {0, 40}, .reserve = 40});
    CHECK(room.at(bar, 1000, 360, 500, 40));
    room.to(1200, 100);
    room.desktop.removeScreen(2);
    CHECK(room.desktop.activeScreen() == 1 && shell.count("close") == 1);
}

CASE("a window that reaches onto the active screen gets the keys without making another screen active")
{
    Wall room;
    Owner owner;
    const WindowId across = room.window(owner, room.layer(0, 0, 100, 100), 1);
    const WindowId beside = room.window(owner, room.layer(0, 0, 100, 100), 2);
    room.desktop.setPlace(across, {980, 100});
    room.desktop.setPlace(beside, {1100, 100});
    room.to(100, 100);
    room.desktop.activate(beside, true);
    CHECK(room.desktop.activeScreen() == 2);
    room.to(110, 100);
    room.desktop.activate(across, true);
    CHECK(room.desktop.focused() == across && room.desktop.activeScreen() == 1);
}

CASE("a window of the desk that is laid over another screen is drawn in the scale of that screen")
{
    Room room;
    Owner owner;
    room.desktop.addScreen({2, {1000, 0, 500, 400}, 2, 60000});
    const WindowId outline = room.desktop.open(owner, 1, room.layer(0, 0, 200, 100), WindowKind::Docked);
    Dock dock{.output = 1, .edges = LeftEdge | TopEdge, .size = {200, 100}, .reserve = -1};
    room.desktop.setDock(outline, dock);
    room.obey(owner, outline);
    room.desktop.publish();
    CHECK(owner.last("configure").scale == 1);
    dock.margins.left = 1100;
    room.desktop.setDock(outline, dock);
    room.desktop.publish();
    CHECK(room.at(outline, 1100, 0, 200, 100) && owner.last("configure").scale == 2);
    CHECK(owner.last("configure").size.width == 200 && owner.last("configure").size.height == 100);
}

CASE("windows come back to the screen that was gone, unless they were moved meanwhile")
{
    Wall room;
    room.to(1200, 100);
    struct One {
        Owner owner;
        LayerId root = 0;
        WindowId window = 0;
    };
    std::array<One, 4> all;
    for (One &one : all) {
        one.root = room.layer(0, 0, 200, 100);
        one.window = room.window(one.owner, one.root);
        CHECK(room.desktop.place(one.window)->x >= 1000);
    }
    auto &[free, large, pulled, small] = all;
    room.desktop.setPlace(free.window, {1290, 20});
    room.desktop.setPlace(pulled.window, {1050, 250});
    room.desktop.setPlace(small.window, {1270, 280});
    room.desktop.setState(large.window, Maximised, true);
    room.follow(large.owner, large.root, large.window);
    CHECK(room.at(large.window, 1000, 0, 500, 400));
    room.desktop.setState(small.window, Minimised, true);

    room.desktop.removeScreen(2);
    room.follow(large.owner, large.root, large.window);
    CHECK(room.at(large.window, 0, 0, 1000, 800));
    for (One *one : {&free, &pulled}) {
        const Rect place = *room.desktop.place(one->window);
        CHECK(place.x >= 0 && place.right() <= 1000 && place.y >= 0 && place.bottom() <= 800);
    }
    const Rect at = *room.desktop.place(pulled.window);
    room.desktop.activate(pulled.window, true);
    room.to(at.x + 50, at.y + 50);
    room.press();
    CHECK(room.desktop.beginMove(pulled.window, pulled.owner.last("press").serial));
    room.to(at.x + 250, at.y + 150);
    room.release();
    const Rect moved = *room.desktop.place(pulled.window);
    CHECK(moved.x == at.x + 200 && moved.y == at.y + 100);

    room.desktop.addScreen({2, {1000, 0, 500, 400}, 1, 60000});
    room.follow(large.owner, large.root, large.window);
    CHECK(room.at(free.window, 1290, 20, 200, 100));
    CHECK(room.at(large.window, 1000, 0, 500, 400));
    CHECK(room.at(pulled.window, moved.x, moved.y, 200, 100));
    room.desktop.setState(large.window, Maximised, false);
    room.follow(large.owner, large.root, large.window);
    CHECK(room.desktop.place(large.window)->x >= 1000 && room.desktop.place(large.window)->width == 200);

    room.desktop.removeScreen(2);
    room.desktop.setState(small.window, Minimised, false);
    const Rect place = *room.desktop.place(small.window);
    CHECK(place.x >= 0 && place.right() <= 1000);
    room.desktop.addScreen({2, {1000, 0, 500, 400}, 1, 60000});
    CHECK(room.at(small.window, 1270, 280, 200, 100));
}

CASE("screens that change together move the windows once")
{
    Room room;
    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 200, 100));
    room.desktop.setPlace(window, {700, 600});
    room.desktop.changeScreens([&] {
        room.desktop.addScreen({1, {800, 0, 1000, 800}, 1, 60000});
        room.desktop.addScreen({2, {0, 0, 800, 600}, 1, 60000});
    });
    CHECK(room.at(window, 1500, 600, 200, 100));
    room.desktop.changeScreens([&] {
        room.desktop.removeScreen(2);
        room.desktop.addScreen({1, {0, 0, 1000, 800}, 1, 60000});
    });
    CHECK(room.at(window, 700, 600, 200, 100));
    room.desktop.addScreen({2, {1000, 0, 1000, 800}, 1, 60000});
    room.desktop.changeScreens([&] {
        room.desktop.changeScreens([&] { room.desktop.removeScreen(1); });
        room.desktop.addScreen({3, {0, 0, 1000, 800}, 1, 60000});
    });
    CHECK(room.at(window, 700, 600, 200, 100));
}

CASE("a maximised window whose screen goes is small again in the same part of the other one")
{
    Wall room;
    Owner owner;
    const LayerId root = room.layer(0, 0, 200, 200);
    const WindowId window = room.window(owner, root);
    room.desktop.shortcutWindowCommand(window, right);
    room.obey(owner, window);
    room.desktop.setPlace(window, {1300, 100});
    room.desktop.setState(window, Maximised, true);
    room.follow(owner, root, window);
    CHECK(room.at(window, 1000, 0, 500, 400));
    room.desktop.removeScreen(2);
    room.follow(owner, root, window);
    CHECK(room.at(window, 0, 0, 1000, 800));
    room.desktop.setState(window, Maximised, false);
    room.follow(owner, root, window);
    CHECK(room.at(window, 700, 300, 200, 200));
}

CASE("a touch panel belongs to the screen of its size, else to the built-in one")
{
    Room room;
    const auto screen = [&](uint32_t name, float x, int wide, int high, bool internal) {
        Screen one{.name = name, .area = {x, 0, 1000, 800}};
        one.millimetresWide = wide;
        one.millimetresHigh = high;
        one.internal = internal;
        room.desktop.addScreen(one);
    };
    screen(1, 0, 600, 340, false);
    screen(2, 1000, 310, 170, true);
    screen(3, 2000, 520, 290, false);
    const auto touched = [&](Size panel) {
        room.desktop.touchDown(room.now, 4, 0.5f, 0.5f, panel);
        const uint32_t active = room.desktop.activeScreen();
        room.desktop.touchUp(room.now, 4);
        return active;
    };
    CHECK(touched({520.4f, 289.6f}) == 3 && touched({600, 340}) == 1 && touched({310, 170}) == 2);
    CHECK(touched({600, 290}) == 2 && touched({}) == 2);
    screen(2, 1000, 310, 170, false);
    CHECK(touched({600, 290}) == 1 && touched({}) == 1);

    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 200, 200));
    room.desktop.setPlace(window, {2400, 300});
    room.desktop.touchDown(room.now, 4, 0.5f, 0.5f, {520, 290});
    CHECK(owner.last("touch").at.x == 100 && owner.last("touch").at.y == 100);
    room.desktop.touchDown(room.now, 5, 0.1f, 0.1f, {600, 340});
    CHECK(room.desktop.activeScreen() == 3);
    room.desktop.touchMoved(room.now, 4, 0.55f, 0.5f);
    CHECK(owner.last("slide").at.x == 150 && owner.last("slide").at.y == 100);
}

namespace
{
struct Pens {
    Room room;
    Owner owner;

    Pens()
    {
        room.desktop.addScreen({.name = 1, .area = {0, 0, 1000, 800}, .scale = 1, .connector = "Left"});
        room.desktop.addScreen({.name = 2, .area = {1000, 100, 500, 400}, .scale = 2, .connector = "Right"});
        room.desktop.tabletDevice({.id = 8, .kind = TabletPenDevice});
        room.desktop.tabletTool({.id = 3, .device = 8});
    }

    bool at(Point share, Point wanted)
    {
        room.desktop.tabletInput({.device = 8, .tool = 3, .phase = TabletPhase::Motion, .point = share});
        const Point now = room.desktop.pointer();
        return std::abs(now.x - wanted.x) < 0.01f && std::abs(now.y - wanted.y) < 0.01f;
    }
};
}

CASE("a finger lands on the screen its panel is tied to")
{
    Pens pens;
    const auto touched = [&](std::string_view output) {
        pens.room.desktop.touchDown(pens.room.now, 4, 0.5f, 0.5f, {}, output);
        const uint32_t active = pens.room.desktop.activeScreen();
        pens.room.desktop.touchUp(pens.room.now, 4);
        return active;
    };
    CHECK(touched("Right") == 2 && touched("Left") == 1 && touched("Right") == 2);
    CHECK(touched("Gone") == 1 && touched("Right") == 2 && touched("") == 1);
}

CASE("a pen covers its screen from the first to the last pixel, and the screen under it is the active one")
{
    Pens pens;
    CHECK(pens.at({0, 0}, {0, 0}) && pens.at({1, 1}, {999, 799}) && pens.at({0.5f, 0.25f}, {499.5f, 199.75f}));
    CHECK(pens.room.desktop.activeScreen() == 1);
    pens.room.desktop.tabletMapped(8, {.output = "Right"});
    CHECK(pens.at({0, 0}, {1000, 100}) && pens.at({0.5f, 0.5f}, {1249.75f, 299.75f}) && pens.at({1, 1}, {1499, 499}));
    CHECK(pens.room.desktop.activeScreen() == 2);
    pens.room.desktop.tabletMapped(8, {.output = "Gone"});
    CHECK(pens.at({0.5f, 0.5f}, {1249.75f, 299.75f}));
    pens.room.desktop.useScreen(1);
    CHECK(pens.at({1, 1}, {999, 799}));
}

CASE("a pen can cover a part of the screen or the whole desktop")
{
    Pens pens;
    pens.room.desktop.tabletMapped(8, {.output = "Left", .area = {0.25f, 0.5f, 0.5f, 0.25f}});
    CHECK(pens.at({0, 0}, {249.75f, 399.5f}) && pens.at({1, 1}, {748.75f, 598.5f}));
    pens.room.desktop.tabletMapped(8, {.output = "Left", .wholeDesktop = true});
    CHECK(pens.at({0, 0}, {0, 0}) && pens.room.desktop.activeScreen() == 1);
    CHECK(pens.at({0.75f, 0.5f}, {1124.25f, 399.5f}) && pens.room.desktop.activeScreen() == 2);
    pens.room.desktop.tabletMapped(8, {.wholeDesktop = true, .area = {0.5f, 0, 0.5f, 1}});
    CHECK(pens.at({0, 0}, {749.5f, 0}) && pens.at({0.5f, 0.5f}, {1124, 399.5f}));
}

CASE("the last pixels of a part are cut like KWin cuts them")
{
    Pens pens;
    pens.room.desktop.tabletMapped(8, {.output = "Left", .area = {0.25f, 0.25f, 0.5f, 0.5f}});
    CHECK(pens.at({1, 1}, {249.75f + 499, 199.75f + 399}));
}

CASE("a finger hides the pointer until the mouse is used, and a pen until it comes back")
{
    Pens pens;
    auto &desktop = pens.room.desktop;
    const auto shown = [&] {
        const Frame frame = desktop.scene().frame({{0, 0, 1000, 800}, 1}, pens.room.now);
        return desktop.cursorStart(frame) != frame.items.size();
    };
    const auto touch = [&] {
        desktop.touchDown(pens.room.now, 4, 0.5f, 0.5f);
        desktop.touchUp(pens.room.now, 4);
    };
    desktop.pointerPlaced(pens.room.now, 0.1f, 0.1f);
    CHECK(shown());
    touch();
    CHECK(!shown());
    desktop.pointerMoved(pens.room.now, 1, 0);
    CHECK(shown());
    touch();
    desktop.pointerButton(pens.room.now, BTN_LEFT, true);
    desktop.pointerButton(pens.room.now, BTN_LEFT, false);
    CHECK(shown());
    touch();
    desktop.pointerAxis(pens.room.now, false, 1, 0, 0, false);
    CHECK(shown());
    touch();
    desktop.tabletInput({.device = 8, .tool = 3, .phase = TabletPhase::ProximityIn, .point = {0.2f, 0.2f}});
    CHECK(shown());
    desktop.tabletInput({.device = 8, .tool = 3, .phase = TabletPhase::ProximityOut});
    CHECK(!shown());
    desktop.pointerMoved(pens.room.now, 1, 0);
    CHECK(shown());
}

CASE("there is no pointer on the screen without a mouse")
{
    Pens pens;
    auto &desktop = pens.room.desktop;
    const auto shown = [&] {
        const Frame frame = desktop.scene().frame({{0, 0, 1000, 800}, 1}, pens.room.now);
        return desktop.cursorStart(frame) != frame.items.size();
    };
    desktop.pointerPlaced(pens.room.now, 0.1f, 0.1f);
    CHECK(shown());
    desktop.setPointerThere(false);
    CHECK(!shown());
    desktop.showPointer(true);
    CHECK(!shown());
    desktop.setPointerThere(true);
    CHECK(shown());
}

CASE("a button of a pen that stands for a mouse button presses where the pen is")
{
    Pens pens;
    pens.room.desktop.tabletMapped(8, {.output = "Right"});
    pens.room.desktop.tabletMouse(pens.room.now, 8, {0.5f, 0.5f});
    CHECK(std::abs(pens.room.desktop.pointer().x - 1249.75f) < 0.01f && std::abs(pens.room.desktop.pointer().y - 299.75f) < 0.01f);
}

CASE("fingers and pens land where they touch a turned screen")
{
    Room room;
    Owner owner;
    const WindowId window = room.window(owner, room.layer(0, 0, 800, 1000));
    room.desktop.tabletDevice({.id = 8, .kind = TabletPenDevice});
    room.desktop.tabletTool({.id = 3, .device = 8});
    struct Turned {
        Turn turn;
        Point at;
        Point pen;
    };
    for (const auto &[turn, at, pen] : {Turned{Turn::Quarter, {600, 100}, {600.25f, 99.9f}}, {Turn::ThreeQuarters, {200, 900}, {199.75f, 900.1f}}, {Turn::MirroredQuarter, {200, 100}, {199.75f, 99.9f}}}) {
        room.desktop.addScreen({.name = 1, .area = {0, 0, 800, 1000}, .turn = turn});
        room.desktop.setPlace(window, {0, 0});
        room.desktop.touchDown(room.now, 1, 0.1f, 0.25f);
        CHECK(std::abs(owner.last("touch").at.x - at.x) < 0.01f && std::abs(owner.last("touch").at.y - at.y) < 0.01f);
        room.desktop.touchMoved(room.now, 1, 0.9f, 0.75f);
        CHECK(std::abs(owner.last("slide").at.x - (800 - at.x)) < 0.01f && std::abs(owner.last("slide").at.y - (1000 - at.y)) < 0.01f);
        room.desktop.touchUp(room.now, 1);
        room.desktop.tabletInput({.device = 8, .tool = 3, .phase = TabletPhase::Motion, .point = {0.1f, 0.25f}});
        CHECK(std::abs(room.desktop.pointer().x - pen.x) < 0.01f && std::abs(room.desktop.pointer().y - pen.y) < 0.01f);
        room.desktop.tabletInput({.device = 8, .tool = 3, .phase = TabletPhase::ProximityOut});
    }
    room.desktop.addScreen({.name = 1, .area = {0, 0, 1000, 800}, .turn = Turn::Half});
    room.desktop.setPlace(window, {0, 0});
    room.desktop.touchDown(room.now, 1, 0.9f, 0.25f);
    CHECK(std::abs(owner.last("touch").at.x - 100) < 0.01f && std::abs(owner.last("touch").at.y - 600) < 0.01f);
}

CASE("the pointer keeps its share of a screen that changes, and goes to the middle of the next one when it is gone")
{
    Room room;
    const auto near = [&](Point at) {
        const Point now = room.desktop.pointer();
        return std::abs(now.x - at.x) < 0.01f && std::abs(now.y - at.y) < 0.01f;
    };
    room.desktop.pointerPlaced(room.now, 0.75f, 0.5f);
    CHECK(near({750, 400}));
    room.desktop.addScreen({.name = 1, .area = {0, 0, 800, 640}, .scale = 1.25f});
    CHECK(near({600, 320}));
    room.desktop.addScreen({.name = 1, .area = {0, 0, 640, 800}, .scale = 1.25f, .turn = Turn::Quarter});
    CHECK(near({480, 400}));
    room.desktop.addScreen({.name = 2, .area = {640, 0, 500, 500}});
    room.desktop.changeScreens([&] {
        room.desktop.addScreen({.name = 1, .area = {500, 0, 640, 800}, .scale = 1.25f});
        room.desktop.addScreen({.name = 2, .area = {0, 0, 500, 500}});
    });
    CHECK(near({980, 400}));
    room.desktop.addScreen({.name = 1, .area = {0, 0, 640, 800}, .scale = 1.25f});
    room.desktop.addScreen({.name = 2, .area = {640, 0, 1829, 1029}});
    room.desktop.pointerPlaced(room.now, 0.9f, 0.5f);
    CHECK(room.desktop.activeScreen() == 2);
    room.desktop.removeScreen(2);
    CHECK(room.desktop.pointer() == (Point{319, 399}) && room.desktop.activeScreen() == 1);
}

CASE("a pointer with places of its own reaches every screen")
{
    Wall room;
    room.desktop.setManners({.crossing = 0});
    room.desktop.pointerPlaced(room.now, 0.8f, 0.1f);
    CHECK(room.desktop.pointer().x == 1200 && room.desktop.pointer().y == 160);
    CHECK(room.desktop.activeScreen() == 2);
}

CASE("Meta with a button moves, turns over and stretches a window and leaves the keys where they are")
{
    constexpr uint32_t meta = 1 << 6;
    constexpr uint32_t shift = 1;
    constexpr uint32_t right = 0x111;
    constexpr uint32_t middle = 0x112;
    Room room;
    Owner back;
    Owner front;
    const LayerId low = room.layer(0, 0, 400, 400);
    const LayerId high = room.layer(0, 0, 400, 400);
    const WindowId below = room.window(back, low);
    const WindowId above = room.window(front, high);
    room.desktop.setPlace(below, {100, 100});
    room.desktop.setPlace(above, {300, 300});
    const auto click = [&](uint32_t button) {
        room.desktop.pointerButton(room.now, button, true);
        room.desktop.pointerButton(room.now, button, false);
    };
    const auto onTop = [&](WindowId window) {
        Owner &owner = window == below ? back : front;
        room.point(5, 5);
        const auto before = owner.count("enter");
        room.point(400, 400);
        return owner.count("enter") > before;
    };
    CHECK(room.desktop.focused() == above && onTop(above));
    room.desktop.setModifiers({.depressed = meta});

    room.point(150, 150);
    room.press();
    CHECK(room.desktop.focused() == above);
    room.point(160, 170);
    room.release();
    CHECK(room.at(below, 110, 120, 400, 400));
    CHECK(room.desktop.focused() == above && onTop(below));
    CHECK(back.count("press") == 0 && back.count("release") == 0);

    click(middle);
    CHECK(onTop(above) && room.desktop.focused() == above);
    click(middle);
    CHECK(onTop(below) && room.desktop.focused() == above);
    CHECK(back.count("press") == 0 && front.count("press") == 0 && back.count("release") == 0 && front.count("release") == 0);

    room.point(690, 690);
    room.desktop.pointerButton(room.now, right, true);
    CHECK(front.last("configure").states & Resizing);
    room.desktop.pointerButton(room.now, right, false);
    CHECK(onTop(above));

    room.desktop.setLimits(above, {400, 400}, {400, 400});
    front.told.clear();
    room.point(690, 690);
    click(right);
    CHECK(front.count("configure") == 0 && front.count("press") == 0 && front.count("release") == 0);

    room.desktop.setModifiers({.depressed = meta | shift});
    room.point(150, 150);
    room.press();
    CHECK(back.count("press") == 1 && room.desktop.focused() == below);
    room.release();
    room.desktop.setModifiers({.latched = meta});
    room.press();
    room.release();
    CHECK(back.count("press") == 1);
}

CASE("over the desktop Meta lets only the left button through")
{
    Room room;
    Owner shell;
    Owner owner;
    const LayerId ground = room.layer(0, 0, 1000, 800);
    const WindowId desktop = room.desktop.open(shell, 1, ground, WindowKind::Docked);
    room.desktop.setLevel(desktop, DesktopLevel);
    room.desktop.setKeys(desktop, Keys::OnClick);
    room.desktop.setDock(desktop, {.edges = allEdges, .reserve = -1});
    room.obey(shell, desktop);
    const WindowId window = room.window(owner, room.layer(0, 0, 200, 200));
    CHECK(room.desktop.focused() == window);
    room.desktop.setModifiers({.depressed = 1 << 6});
    room.point(50, 50);
    shell.told.clear();
    for (const uint32_t button : {0x111u, 0x112u}) {
        room.desktop.pointerButton(room.now, button, true);
        room.desktop.pointerButton(room.now, button, false);
    }
    CHECK(shell.count("press") == 0 && shell.count("release") == 0);
    room.press();
    CHECK(shell.count("press") == 1 && room.desktop.focused() == window);
    room.release();
    CHECK(shell.count("release") == 1);
    room.point(60, 60);
    CHECK(room.at(desktop, 0, 0, 1000, 800));
}

CASE("windows of a removed desktop go to the one that takes its number, under the active window")
{
    Room room;
    Owner owners[4];
    const std::vector<VirtualDesktopInfo> three{{"one", "One"}, {"two", "Two"}, {"three", "Three"}};
    CHECK(room.desktop.configureDesktops(three, 1, "one"));
    const auto open = [&](Owner &owner) {
        const WindowId window = room.window(owner, room.layer(0, 0, 300, 300));
        room.desktop.setPlace(window, {100, 100});
        return window;
    };
    Watched watcher;
    room.desktop.watch(watcher);
    const auto home = [&](WindowId window) {
        room.desktop.publish();
        return watcher.known.at(window).desktops;
    };
    const auto entered = [&](Owner &owner) {
        room.point(5, 5);
        const auto before = owner.count("enter");
        room.point(200, 200);
        return owner.count("enter") > before;
    };
    using Homes = std::vector<std::string>;
    const WindowId first = open(owners[0]);
    room.desktop.switchDesktop("three");
    const WindowId last = open(owners[1]);
    room.desktop.switchDesktop("two");
    const WindowId middle = open(owners[2]);
    room.desktop.switchDesktop("one");
    CHECK(room.desktop.focused() == first);

    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    CHECK(home(last) == Homes{"two"} && room.desktop.focused() == first);
    room.desktop.switchDesktop("two");
    CHECK(room.desktop.focused() == middle && entered(owners[1]));
    room.desktop.switchDesktop("one");

    CHECK(room.desktop.configureDesktops({{"one", "One"}}, 1, "one"));
    CHECK(home(last) == Homes{"one"} && home(middle) == Homes{"one"} && home(first) == Homes{"one"});
    CHECK(room.desktop.focused() == first && entered(owners[0]));

    CHECK(room.desktop.configureDesktops(three, 1, "one"));
    room.desktop.switchDesktop("two");
    const WindowId lone = open(owners[3]);
    CHECK(room.desktop.focused() == lone);
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"three", "Three"}}, 1, "three"));
    CHECK(home(lone) == Homes{"three"} && room.desktop.focused() != lone);

    CHECK(home(first) == Homes{"one"} && room.desktop.configureDesktops(three, 1, "three"));
    CHECK(room.desktop.configureDesktops({{"two", "Two"}, {"three", "Three"}}, 1, "three"));
    CHECK(home(first) == Homes{"two"});
    room.desktop.unwatch(watcher);
}

CASE("a window from a removed desktop gets the resting pointer when its place in the stack stays")
{
    Room room;
    Owner lower, upper;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "two"));
    const auto put = [&](Owner &owner, float x) {
        const WindowId window = room.window(owner, room.layer(0, 0, 100, 100));
        room.desktop.setPlace(window, {x, 100});
        return window;
    };
    put(lower, 400);
    room.desktop.switchDesktop("one");
    const WindowId active = put(upper, 100);
    const auto before = lower.count("enter");
    room.point(450, 150);
    CHECK(lower.count("enter") == before);

    CHECK(room.desktop.configureDesktops({{"one", "One"}}, 1, "one"));
    CHECK(lower.count("enter") == before + 1 && room.desktop.focused() == active);
}

CASE("a script places large and minimised windows, and what they go back to stays")
{
    for (const uint32_t state : std::array<uint32_t, 4>{Maximised, FullScreen, TiledLeft, Minimised}) {
        FramedRoom room;
        Watched watched;
        room.desktop.watch(watched);
        Owner owner;
        const LayerId root = room.layer(0, 0, 400, 300);
        const WindowId window = room.framed(owner, root);
        room.bar(window);
        const auto settle = [&] {
            const Size asked = owner.last("configure").size;
            room.size(root, asked.width, asked.height);
            room.obey(owner, window);
            room.desktop.publish();
        };
        const float title = state == FullScreen ? 0 : 48;
        const auto turn = [&](bool on) {
            state == TiledLeft ? room.desktop.setTile(window, on ? LeftEdge | TopEdge | BottomEdge : 0u) : room.desktop.setState(window, state, on);
            settle();
        };
        room.desktop.setRect(window, {100, 80, 400, 348});
        settle();
        turn(true);
        CHECK(watched.known.at(window).states & state);
        room.desktop.setRect(window, {60, 100, 500, 350});
        settle();
        CHECK(watched.known.at(window).states & state);
        CHECK((watched.known.at(window).place == Rect{60, 100, 500, 350}));
        if (state != Minimised) {
            CHECK(room.at(window, 60, 100 + title, 500, 350 - title));
        }
        turn(false);
        CHECK(!(watched.known.at(window).states & state));
        CHECK(state == Minimised ? room.at(window, 60, 148, 500, 302) : room.at(window, 100, 128, 400, 300));
        room.desktop.unwatch(watched);
    }
}

CASE("the side a window was pulled by holds only while the pointer stays on it")
{
    for (const bool stays : {true, false}) {
        FramedRoom room;
        Owner owner;
        const LayerId root = room.layer(0, 0, 400, 300);
        const WindowId window = room.framed(owner, root);
        room.bar(window);
        const auto settle = [&](float more) {
            const Size asked = owner.last("configure").size;
            room.size(root, asked.width, asked.height + more);
            room.obey(owner, window);
        };
        room.point(500, 222);
        room.press();
        room.point(500, stays ? 182 : 560);
        settle(0);
        settle(0);
        CHECK(room.at(window, 300, stays ? 234 : 526, 400, stays ? 340 : 48));
        room.release();
        settle(0);
        room.desktop.setRect(window, {100, 100, 400, 348});
        settle(10);
        CHECK(room.at(window, 100, stays ? 138 : 148, 400, 310));
    }
}

namespace
{
struct TwoScales : FramedRoom {
    TwoScales()
    {
        desktop.addScreen({.name = 1, .area = {0, 0, 1829, 1029}, .scale = 1.05f, .whole = {1920 / 1.05f, 1080 / 1.05f}});
        desktop.addScreen({.name = 2, .area = {1829, 0, 1024, 768}, .scale = 1, .whole = {1024, 768}});
        desktop.setManners({.crossing = 0, .cornersHold = false});
    }
    void answer(Owner &owner, WindowId window, LayerId root)
    {
        const Told &asked = owner.last("configure");
        if (asked.size.width > 0) {
            size(root, std::round(asked.size.width), std::round(asked.size.height));
        }
        obey(owner, window);
        desktop.publish();
    }
};

class ScaledOwner : public Owner
{
public:
    void configure(uint32_t window, uint32_t serial, Size size, uint32_t states, float factor) override
    {
        Owner::configure(window, serial, size, states, factor);
        scale = factor;
    }
    void screens(uint32_t window, const WindowScreens &screens) override
    {
        told.push_back({.what = "screens", .target = window});
        on = screens;
    }
    float scale = 0;
    WindowScreens on;
};

bool same(const WindowScreens &one, uint32_t own, uint32_t main, const std::vector<uint32_t> &all)
{
    if (one == WindowScreens{own, main, all}) {
        return true;
    }
    std::cerr << "home " << one.home << " main " << one.main << " of " << one.all.size() << '\n';
    return false;
}
}

CASE("a window takes the scale and the pixels of the screen it is sent to")
{
    for (const uint32_t state : {uint32_t{Maximised}, uint32_t{FullScreen}, uint32_t{0}}) {
        TwoScales room;
        ScaledOwner owner;
        const LayerId root = room.layer(0, 0, 400, 300);
        const WindowId window = room.window(owner, root);
        room.desktop.publish();
        CHECK(owner.scale == 1.05f);
        if (state) {
            room.desktop.setState(window, state, true);
            room.answer(owner, window, root);
        }
        const auto send = [&](uint32_t screen) {
            room.desktop.shortcutWindowCommand(window, 32 + screen);
            CHECK(std::abs(owner.scale - (screen ? 1.0f : 1.05f)) < 0.001f || !state);
            if (state) {
                room.answer(owner, window, root);
            }
            room.desktop.publish();
            CHECK(std::abs(owner.scale - (screen ? 1.0f : 1.05f)) < 0.001f);
            room.answer(owner, window, root);
        };
        send(1);
        CHECK(same(owner.on, 2, 2, {2}));
        if (state) {
            CHECK(room.at(window, 1829, 0, 1024, 768));
        }
        send(0);
        CHECK(same(owner.on, 1, 1, {1}));
        if (state) {
            CHECK(room.at(window, 0, 0, 1920 / 1.05f, 1080 / 1.05f));
        }
    }
}

CASE("a window that counts in pixels keeps them on every screen")
{
    TwoScales room;
    ScaledOwner owner;
    Watched watcher;
    room.desktop.watch(watcher);
    const auto pixels = [](float length) { return length / 1.05f; };
    const LayerId root = room.layer(0, 0, pixels(420), pixels(260));
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setManner(window, WindowType::Normal, Exact);
    room.desktop.setFramed(window, true);
    room.bar(window);
    room.obey(owner, window);
    room.desktop.publish();
    const auto stands = [&](float x, float y, float width, float height) {
        const Rect got = watcher.known.at(window).place;
        const bool good = std::abs(got.x - pixels(x)) < 0.002f && std::abs(got.y - pixels(y)) < 0.002f && std::abs(got.width - pixels(width)) < 0.002f && std::abs(got.height - pixels(height)) < 0.002f;
        if (!good) {
            std::cerr << got.x * 1.05f << ' ' << got.y * 1.05f << ' ' << got.width * 1.05f << ' ' << got.height * 1.05f << '\n';
        }
        return good;
    };
    const auto answer = [&] {
        const Size asked = owner.last("configure").size;
        CHECK(std::abs(asked.width * 1.05f - std::round(asked.width * 1.05f)) < 0.002f && std::abs(asked.height * 1.05f - std::round(asked.height * 1.05f)) < 0.002f);
        if (asked.width > 0) {
            room.size(root, asked.width, asked.height);
        }
        room.obey(owner, window);
        room.desktop.publish();
    };
    answer();
    room.desktop.setPlace(window, {2141, 236});
    room.desktop.publish();
    CHECK(owner.scale == 1);
    CHECK(stands(2248, 248, 420, 310));
    for (int i = 0; i < 3; ++i) {
        room.desktop.shortcutWindowCommand(window, 32);
        answer();
        CHECK(stands(750, 385, 420, 310));
        room.desktop.shortcutWindowCommand(window, 33);
        answer();
        CHECK(stands(2248, 248, 420, 310));
    }
    for (const uint32_t state : {uint32_t{FullScreen}, uint32_t{Maximised}}) {
        room.desktop.setState(window, state, true);
        answer();
        CHECK(stands(1920, 0, 1075, 806));
        room.desktop.setState(window, state, false);
        answer();
        CHECK(stands(2248, 248, 420, 310));
    }
    room.desktop.addScreen({.name = 2, .area = {1829, 0, 1024, 768}, .scale = 2, .whole = {1024, 768}});
    room.desktop.publish();
    room.desktop.shortcutWindowCommand(window, 32);
    room.desktop.publish();
    CHECK(owner.scale == 1.05f);
    room.size(root, 210, 130);
    room.obey(owner, window);
    room.desktop.publish();
    const Rect last = watcher.known.at(window).place;
    CHECK(last.width == 210 && last.height == 178 && last.x * 2 == std::round(last.x * 2) && last.y * 2 == std::round(last.y * 2));
    room.desktop.unwatch(watcher);
}

CASE("a window on its way to another screen is not called back by a change of the focus")
{
    TwoScales room;
    ScaledOwner owner;
    Owner another;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.window(owner, root);
    room.desktop.setState(window, Maximised, true);
    room.answer(owner, window, root);
    room.desktop.shortcutWindowCommand(window, 33);
    room.window(another, room.layer(0, 0, 200, 100));
    room.desktop.publish();
    CHECK(owner.last("configure").size.width == 1024 && owner.last("configure").size.height == 768);
    room.answer(owner, window, root);
    CHECK(room.at(window, 1829, 0, 1024, 768));
}

CASE("a window that is carried over takes the scale of the screen under its middle")
{
    TwoScales room;
    ScaledOwner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.window(owner, root);
    room.desktop.setRect(window, {1600, 100, 420, 420});
    room.answer(owner, window, root);
    CHECK(owner.scale == 1.05f);
    CHECK(same(owner.on, 1, 1, {1, 2}));
    const size_t before = owner.count("configure");
    room.desktop.setRect(window, {1640, 100, 420, 420});
    room.desktop.publish();
    CHECK(owner.scale == 1 && owner.count("configure") == before + 1);
    CHECK(same(owner.on, 2, 2, {1, 2}));
    room.answer(owner, window, root);
    room.desktop.publish();
    CHECK(owner.count("configure") == before + 1);
    const size_t told = owner.count("screens");
    room.desktop.setRect(window, {1650, 100, 420, 420});
    room.desktop.publish();
    CHECK(owner.count("screens") == told);
    room.desktop.setRect(window, {1829, 100, 420, 420});
    room.desktop.publish();
    CHECK(same(owner.on, 2, 2, {2}));
    room.desktop.setRect(window, {1828.5f, 100, 420, 420});
    room.desktop.publish();
    CHECK(same(owner.on, 2, 2, {1, 2}));
}

CASE("a window that hangs over the gap below a small screen belongs to the screen nearest to its middle")
{
    TwoScales room;
    ScaledOwner owner;
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.window(owner, root);
    room.desktop.setRect(window, {1680, 600, 420, 420});
    room.answer(owner, window, root);
    CHECK(same(owner.on, 2, 1, {1, 2}));
}

CASE("a window that opens maximised is asked for the size of the active screen at once")
{
    TwoScales room;
    ScaledOwner owner;
    room.point(2300, 300);
    room.desktop.publish();
    const LayerId root = room.layer(0, 0, 0, 0);
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setState(window, Maximised, true);
    CHECK(owner.scale == 1 && owner.last("configure").size.width == 1024 && owner.last("configure").size.height == 768);
    room.answer(owner, window, root);
    CHECK(room.at(window, 1829, 0, 1024, 768));
    CHECK(same(owner.on, 2, 2, {2}));
}

CASE("a menu that closes while the desktop is shown gives the keys back to the desktop")
{
    Room room;
    Owner owner;
    const auto open = [&](uint32_t object, uint32_t level) {
        const WindowId id = room.desktop.open(owner, object, room.layer(0, 0, 100, 100), WindowKind::Docked);
        room.desktop.setLevel(id, level);
        room.desktop.setKeys(id, level == DesktopLevel ? Keys::OnClick : Keys::Always);
        room.desktop.setDock(id, {.edges = allEdges, .reserve = -1});
        room.obey(owner, id);
        return id;
    };
    const WindowId wall = open(10, DesktopLevel);
    const WindowId window = room.window(owner, room.layer(0, 0, 300, 200), 1);
    room.desktop.activate(window);
    room.desktop.showDesktop(true);
    CHECK(room.desktop.focused() == wall);
    const WindowId menu = open(11, OverlayLevel);
    CHECK(room.desktop.focused() == menu);
    room.desktop.closeWindow(menu);
    CHECK(room.desktop.focused() == wall);
    room.desktop.showDesktop(false);
    CHECK(room.desktop.focused() == window);
    const WindowId again = open(12, OverlayLevel);
    CHECK(room.desktop.focused() == again);
    room.desktop.closeWindow(again);
    CHECK(room.desktop.focused() == window);
}

CASE("anything but a panel or a window of the desktop itself ends showing the desktop")
{
    Room room;
    Owner owner;
    uint32_t object = 1;
    const auto open = [&](uint32_t client, WindowType type, uint32_t level, WindowKind kind = WindowKind::Docked) {
        const LayerId id = LayerId{client} << 32 | ++room.layers;
        room.desktop.scene().create(id);
        room.desktop.scene().apply({SetProperty{id, Property::Width, 100}, SetProperty{id, Property::Height, 100}, SetColor{id, {1, 1, 1, 1}}}, room.now);
        const WindowId window = room.desktop.open(owner, ++object, id, kind);
        room.desktop.setManner(window, type, 0);
        room.desktop.setLevel(window, level);
        if (kind == WindowKind::Docked) {
            room.desktop.setDock(window, {.edges = TopEdge, .size = {100, 100}});
        }
        room.obey(owner, window);
        return window;
    };
    open(5, WindowType::Desktop, DesktopLevel);
    const WindowId window = open(6, WindowType::Normal, NormalLevel, WindowKind::Normal);
    Watched watched;
    room.desktop.watch(watched);
    const auto shown = [&] {
        room.desktop.publish();
        return watched.desktop;
    };
    room.desktop.activate(window);
    room.desktop.showDesktop(true);
    open(5, WindowType::OnScreenDisplay, OnScreenLevel);
    CHECK(shown());
    open(6, WindowType::Dock, AboveLevel);
    CHECK(shown());
    open(6, WindowType::InputMethod, OnScreenLevel);
    CHECK(shown());
    owner.told.clear();
    open(6, WindowType::OnScreenDisplay, OnScreenLevel);
    CHECK(!shown());
    CHECK(room.desktop.focused() == window);
    room.desktop.showDesktop(true);
    open(7, WindowType::Normal, OverlayLevel);
    CHECK(!shown());
    room.desktop.showDesktop(true);
    open(7, WindowType::Normal, NormalLevel, WindowKind::Normal);
    CHECK(!shown());
    room.desktop.unwatch(watched);
}

CASE("showing the desktop gives the keys to the desktop of the active screen and takes them back with the last window on top")
{
    TwoScales room;
    Owner owner;
    std::map<uint32_t, WindowId> desktops;
    for (const uint32_t screen : {1u, 2u}) {
        const WindowId id = room.desktop.open(owner, 10 + screen, room.layer(0, 0, 100, 100), WindowKind::Docked);
        room.desktop.setLevel(id, DesktopLevel);
        room.desktop.setKeys(id, Keys::OnClick);
        room.desktop.setDock(id, {.output = screen, .edges = LeftEdge | TopEdge | RightEdge | BottomEdge});
        room.obey(owner, id);
        desktops[screen] = id;
    }
    const WindowId one = room.window(owner, room.layer(0, 0, 300, 200), 1);
    const LayerId root = room.layer(0, 0, 300, 200);
    const WindowId two = room.window(owner, root, 2);
    Watched watched;
    room.desktop.watch(watched);
    room.desktop.setRect(two, {2000, 100, 420, 420});
    room.answer(owner, two, root);
    room.desktop.activate(one);
    room.desktop.showDesktop(true);
    CHECK(owner.last("focus").target == 11);
    room.desktop.showDesktop(false);
    CHECK(owner.last("focus").target == 1);
    room.desktop.activate(two);
    room.desktop.shortcutWindowCommand(two, 2);
    room.desktop.publish();
    CHECK(watched.stack.back() == one);
    room.desktop.showDesktop(true);
    CHECK(owner.last("focus").target == 12);
    room.desktop.showDesktop(false);
    room.desktop.publish();
    CHECK(owner.last("focus").target == 2);
    CHECK(watched.stack.back() == two);
    room.desktop.showDesktop(true);
    room.point(500, 500);
    room.desktop.showDesktop(false);
    CHECK(owner.last("focus").target == 1);
    room.desktop.unwatch(watched);
}
