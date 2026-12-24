// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "loop.h"
#include "room.h"
#include "settings.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <span>
#include <unistd.h>
#include <utility>

namespace
{
using Changes = std::vector<RuleChange>;

RuleBook book(const std::string &text)
{
    static int number = 0;
    const auto file = std::filesystem::temp_directory_path() / ("window-rules-" + std::to_string(getpid()) + "-" + std::to_string(++number));
    std::ofstream(file) << text;
    RuleBook made = RuleBook::read(Settings::read({file}));
    std::filesystem::remove(file);
    return made;
}

RuleBook forApp(const std::string &text)
{
    return book("[General]\nrules=a\n[a]\nwmclass=app\nwmclassmatch=1\n" + text);
}

struct Ruled : Room {
    explicit Ruled(const std::string &text = {})
    {
        desktop.watch(watcher);
        if (!text.empty()) {
            desktop.setRules(forApp(text));
        }
    }
    ~Ruled()
    {
        desktop.unwatch(watcher);
    }

    WindowId open(Owner &owner, const std::string &app = "app", Size size = {400, 300})
    {
        const uint32_t object = ++objects;
        roots[object] = layer(0, 0, size.width, size.height);
        const WindowId id = desktop.open(owner, object, roots[object], WindowKind::Normal);
        desktop.setApp(id, app);
        desktop.committed(owner);
        settle(owner, id, object);
        return id;
    }
    void settle(Owner &owner, WindowId id, uint32_t object)
    {
        const Told &asked = owner.last("configure");
        CHECK(asked.target == object);
        if (asked.size.width > 0) {
            size(roots[object], asked.size.width, asked.size.height);
        }
        obey(owner, id);
    }
    const WindowInfo &info(WindowId id)
    {
        desktop.publish();
        return watcher.known.at(id);
    }
    uint32_t states(WindowId id)
    {
        return info(id).states;
    }
    Changes told()
    {
        desktop.publish();
        return std::exchange(watcher.rules, {});
    }

    Watched watcher;
    uint32_t objects = 0;
    std::map<uint32_t, LayerId> roots;
};
}

CASE("a rule decides what a new window of its application is like")
{
    Ruled room("skiptaskbarrule=2\nskiptaskbar=true\nskipswitcherrule=3\nskipswitcher=true\naboverule=2\nabove=true\nnoborderrule=2\nnoborder=true\ndesktopfilerule=2\ndesktopfile=other\n");
    Owner owner, stranger;
    const WindowId plain = room.open(stranger, "elsewhere");
    const WindowId ruled = room.open(owner);
    CHECK((room.info(ruled).hints & 3) == (NotInTaskBar | NotInSwitcher) && room.info(ruled).states & KeptAbove && room.info(ruled).app == "other");
    CHECK(!(room.info(plain).hints & 3) && !(room.info(plain).states & KeptAbove) && room.info(plain).app == "elsewhere");
    CHECK(room.info(ruled).identity.className == "app");
    room.desktop.activate(plain);
    CHECK((room.watcher.stack == std::vector{plain, ruled}));

    room.desktop.setFramed(ruled, true);
    room.desktop.setFramed(plain, true);
    CHECK((room.states(ruled) & (Framed | Undressed)) == Undressed && (room.states(plain) & (Framed | Undressed)) == Framed);
    room.desktop.setBare(ruled, false);
    CHECK((room.states(ruled) & (Framed | Undressed)) == Undressed);

    room.desktop.setHints(ruled, 0);
    CHECK((room.info(ruled).hints & 3) == NotInTaskBar);
    room.desktop.setState(ruled, KeptAbove, false);
    CHECK(room.states(ruled) & KeptAbove);
    room.desktop.setApp(ruled, "app");
    CHECK(room.info(ruled).app == "other");
}

CASE("the keys of a window come from its rule and are remembered")
{
    Owner owner;
    const auto keys = [](Ruled &room, WindowId id) { return std::pair(room.info(id).shortcut, room.info(id).shortcutFixed); };
    for (const auto &[policy, first, fixed, later] : {std::tuple{2, "Meta+X", true, "Meta+X"}, std::tuple{3, "Meta+X", false, "Meta+Y"}, std::tuple{4, "Meta+X", false, "Meta+Y"},
                                                      std::tuple{5, "Meta+X", false, "Meta+Y"}, std::tuple{6, "Meta+X", true, "Meta+X"}, std::tuple{1, "", false, "Meta+Y"}}) {
        Ruled room("shortcut=Meta+X\nshortcutrule=" + std::to_string(policy) + '\n');
        const WindowId window = room.open(owner);
        CHECK(keys(room, window) == std::pair(std::string(first), fixed));
        room.told();
        room.desktop.setWindowShortcut(window, "Meta+Y");
        CHECK(keys(room, window) == std::pair(std::string(later), fixed));
        const Changes told = room.told();
        CHECK((std::ranges::find(told, RuleChange{"a", "shortcut", "Meta+Y"}) != told.end()) == (policy == 4));
        room.desktop.setRules({});
        CHECK(keys(room, window) == std::pair(std::string(later), false));
    }
}

CASE("a window opens at the place and in the size its rule gives")
{
    Ruled room("positionrule=3\nposition=100,50\nsizerule=3\nsize=500,350\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(room.at(window, 100, 50, 500, 350));
    CHECK((room.states(window) & (Resizable | NotMovable)) == Resizable);
    room.desktop.take(window, false);
    room.desktop.pointerPlaced(room.now, 0.5f, 0.9f);
    room.press();
    room.release();
    CHECK(!room.at(window, 100, 50, 500, 350));
}

CASE("a forced place and size hold against the mouse and the application")
{
    Ruled room("positionrule=2\nposition=100,50\nsizerule=2\nsize=500,350\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK((room.states(window) & (Resizable | NotMovable)) == NotMovable);
    room.desktop.take(window, false);
    room.desktop.take(window, true);
    room.point(700, 700);
    room.press();
    room.release();
    CHECK(room.at(window, 100, 50, 500, 350));
    room.desktop.askPlace(window, {{300, 300, 200, 100}, AskedX | AskedY | AskedWidth | AskedHeight});
    room.settle(owner, window, 1);
    CHECK(room.at(window, 100, 50, 500, 350));
}

CASE("a place off every screen is not used")
{
    Ruled room("positionrule=2\nposition=5000,50\n");
    Owner owner;
    CHECK(room.at(room.open(owner), 300, 250, 400, 300));
}

CASE("a rule keeps a window filled, whole-screen or minimised")
{
    for (const auto &[text, state] : {std::pair{"maximizevertrule=2\nmaximizevert=true\nmaximizehorizrule=2\nmaximizehoriz=true\n", uint32_t{Maximised}},
                                      std::pair{"maximizevertrule=2\nmaximizevert=true\nmaximizehorizrule=2\n", uint32_t{MaximisedAlong}},
                                      std::pair{"fullscreenrule=2\nfullscreen=true\n", uint32_t{FullScreen}}}) {
        Ruled room(text);
        Owner owner;
        const WindowId window = room.open(owner);
        CHECK((room.states(window) & (anyMaximised | FullScreen)) == state);
        room.desktop.setState(window, state, false);
        room.settle(owner, window, 1);
        CHECK((room.states(window) & (anyMaximised | FullScreen)) == state);
        room.desktop.setTile(window, LeftEdge);
        CHECK(!(room.states(window) & anyTile));
        room.desktop.take(window, false);
        CHECK(!(room.states(window) & Moving));
        CHECK(bool(room.states(window) & NotMaximisable) == (state != FullScreen));
    }
    Ruled room("minimizerule=2\nminimize=true\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(room.states(window) & Minimised && !(room.states(window) & Unseen));
    room.desktop.activate(window);
    CHECK(room.states(window) & Minimised && room.desktop.focused() == 0);
}

CASE("a rule keeps a window from being filled, whole-screen or minimised")
{
    Ruled room("maximizevertrule=2\nmaximizehorizrule=2\nfullscreenrule=2\nminimizerule=2\ncloseablerule=2\n");
    Owner owner;
    const WindowId window = room.open(owner);
    const Rect place = *room.desktop.place(window);
    for (const uint32_t state : {uint32_t{Maximised}, uint32_t{FullScreen}, uint32_t{Minimised}}) {
        room.desktop.setState(window, state, true);
        room.settle(owner, window, 1);
        CHECK(!(room.states(window) & state) && *room.desktop.place(window) == place);
    }
    constexpr uint32_t barred = NotClosable | NotMovable | NotMinimisable | NotMaximisable | NotFullScreenable;
    CHECK((room.states(window) & barred) == (NotClosable | NotMinimisable | NotMaximisable | NotFullScreenable));
    room.desktop.askToClose(window);
    CHECK(owner.count("close") == 0);
    Owner other;
    const WindowId free = room.open(other, "elsewhere");
    CHECK(!(room.states(free) & barred));
    room.desktop.askToClose(free);
    CHECK(other.count("close") == 1);
}

CASE("an application may leave a state it only starts with")
{
    Ruled room("maximizevertrule=3\nmaximizevert=true\nmaximizehorizrule=3\nmaximizehoriz=true\nsizerule=3\nsize=500,350\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(room.at(window, 0, 0, 1000, 800));
    room.desktop.setState(window, Maximised, false);
    room.settle(owner, window, 1);
    CHECK(room.at(window, 250, 225, 500, 350));
}

CASE("a window opens on the desktop of its rule and the view follows it")
{
    Ruled room;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    room.desktop.setRules(forApp("desktopsrule=2\ndesktops=two\n"));
    Owner owner, other;
    const WindowId plain = room.open(other, "elsewhere");
    CHECK(room.info(plain).desktops == std::vector<std::string>{"one"} && room.watcher.current == "one");
    const WindowId window = room.open(owner);
    CHECK(room.info(window).desktops == std::vector<std::string>{"two"} && room.watcher.current == "two" && room.desktop.focused() == window);
    room.desktop.setWindowDesktops(window, {"one"});
    CHECK(room.info(window).desktops == std::vector<std::string>{"two"});
    room.desktop.setWindowDesktops(plain, {"two"});
    CHECK(room.info(plain).desktops == std::vector<std::string>{"two"});
}

CASE("rules changed in the settings act on open windows")
{
    Ruled room;
    Owner owner, other;
    const WindowId window = room.open(owner);
    const WindowId next = room.open(other, "elsewhere");
    room.desktop.activate(window);
    CHECK(room.info(window).opacity == 1 && room.desktop.focused() == window);

    room.desktop.setRules(forApp("opacityactiverule=2\nopacityactive=80\nopacityinactiverule=2\nopacityinactive=50\npositionrule=5\nposition=10,20\nfullscreenrule=2\nfullscreen=true\n"));
    NEAR(room.info(window).opacity, 0.8, 0.001);
    CHECK(room.states(window) & FullScreen);
    CHECK((room.told() == Changes{{"a", "positionrule", ""}}));
    room.desktop.activate(next);
    NEAR(room.info(window).opacity, 0.5, 0.001);
    CHECK(room.info(next).opacity == 1);

    room.desktop.setRules({});
    CHECK(room.states(window) & FullScreen);
    room.desktop.setState(window, FullScreen, false);
    room.settle(owner, window, 1);
    CHECK(room.at(window, 10, 20, 400, 300));

    room.desktop.activate(window);
    room.desktop.setRules(forApp("acceptfocusrule=2\n"));
    CHECK(room.desktop.focused() == next);
    room.point(200, 100);
    room.press();
    room.release();
    CHECK(room.desktop.focused() == next);
}

CASE("the limits of a rule count more than those of the application")
{
    Ruled room("minsizerule=2\nminsize=300,200\nmaxsizerule=2\nmaxsize=450,350\n");
    Owner owner;
    const WindowId window = room.open(owner);
    room.desktop.setLimits(window, {400, 300}, {400, 300});
    CHECK(room.states(window) & Resizable);
    const auto pulled = [&](float x, float y) {
        room.desktop.take(window, true);
        room.point(x, y);
        room.settle(owner, window, 1);
        room.press();
        room.release();
        room.settle(owner, window, 1);
        const Rect place = *room.desktop.place(window);
        return Size{place.width, place.height};
    };
    CHECK((pulled(990, 790) == Size{450, 350}));
    CHECK((pulled(10, 10) == Size{300, 200}));
    room.desktop.setRules({});
    CHECK(!(room.states(window) & Resizable));
}

CASE("a layer of a rule holds whatever the window is")
{
    Ruled room("layerrule=2\nlayer=1\n");
    Owner owner, other;
    const WindowId low = room.open(owner);
    const WindowId plain = room.open(other, "elsewhere");
    room.desktop.activate(low);
    room.desktop.publish();
    CHECK(room.desktop.focused() == low && (room.watcher.stack == std::vector{low, plain}));
    room.desktop.setState(low, KeptAbove, true);
    room.desktop.publish();
    CHECK((room.watcher.stack == std::vector{low, plain}));
}

CASE("a rule takes the shortcuts of the desktop from a window")
{
    Ruled room("disableglobalshortcutsrule=2\ndisableglobalshortcuts=true\n");
    Owner owner, other;
    Loop loop;
    constexpr uint32_t sideButton = 0x113;
    const std::array<uint32_t, 4> table{3, sideButton, 0, 1};
    CHECK(room.desktop.shortcuts().replace(room.watcher, loop, -1, 0, 0, 0, std::as_bytes(std::span(table))));
    const auto reaches = [&](Owner &under) {
        const size_t before = under.count("press");
        room.desktop.pointerButton(room.now, sideButton, true);
        room.desktop.pointerButton(room.now, sideButton, false);
        return under.count("press") > before;
    };
    room.point(500, 400);
    const WindowId plain = room.open(other, "elsewhere");
    CHECK(!reaches(other));
    room.open(owner);
    CHECK(reaches(owner));
    room.desktop.activate(plain);
    CHECK(!reaches(other));
    room.desktop.shortcuts().remove(room.watcher);
}

CASE("a rule finds a window by its title when the title comes")
{
    Ruled room;
    room.desktop.setRules(book("[General]\nrules=a\n[a]\ntitle=Notes\ntitlematch=2\naboverule=2\nabove=true\n"));
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(!(room.states(window) & KeptAbove));
    room.desktop.setTitle(window, "My Notes today");
    CHECK(room.states(window) & KeptAbove);
}

CASE("a class told for a window counts more than the name of its program")
{
    Ruled room;
    room.desktop.setRules(book("[General]\nrules=a\n[a]\nwmclass=xterm XTerm\nwmclassmatch=1\nwmclasscomplete=true\nwindowrole=main\nwindowrolematch=1\naboverule=2\nabove=true\n"));
    Owner owner, other;
    const WindowId window = room.open(owner);
    room.desktop.setClass(window, {"xterm", "XTerm", "", ""});
    CHECK(!(room.states(window) & KeptAbove));
    room.desktop.setClass(window, {"xterm", "XTerm", "main", ""});
    CHECK(room.states(window) & KeptAbove);
    CHECK((room.info(window).identity == WindowClass{"xterm", "XTerm", "main", ""}));
}

CASE("a rule remembers how the window was left")
{
    Ruled room("positionrule=4\nposition=100,50\nsizerule=4\nsize=500,350\naboverule=4\nmaximizevertrule=4\nmaximizehorizrule=4\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(room.at(window, 100, 50, 500, 350) && room.told().empty());
    room.desktop.setRect(window, {120, 70, 500, 350});
    CHECK((room.told() == Changes{{"a", "position", "120,70"}}));
    room.desktop.setState(window, KeptAbove, true);
    CHECK((room.told() == Changes{{"a", "above", "true"}}));
    room.desktop.setState(window, Maximised, true);
    room.settle(owner, window, 1);
    CHECK((room.told() == Changes{{"a", "maximizevert", "true"}, {"a", "maximizehoriz", "true"}}));
    room.desktop.closeWindow(window);

    Owner later;
    const WindowId again = room.open(later);
    CHECK(room.at(again, 0, 0, 1000, 800) && room.states(again) & KeptAbove);
    room.desktop.setState(again, Maximised, false);
    room.settle(later, again, 2);
    CHECK(room.at(again, 120, 70, 500, 350));
}

CASE("what a window was last is remembered when it closes at once")
{
    Ruled room("aboverule=4\n");
    Owner owner;
    const WindowId window = room.open(owner);
    CHECK(room.told().empty());
    room.desktop.setState(window, KeptAbove, true);
    room.desktop.closeWindow(window);
    CHECK((room.told() == Changes{{"a", "above", "true"}}));
}

CASE("a window filled one way by a rule chooses its other side itself")
{
    for (const auto &[text, asked, across] : {std::tuple{"maximizevertrule=2\nmaximizevert=true\n", Size{0, 800}, false}, std::tuple{"maximizehorizrule=3\nmaximizehoriz=true\n", Size{1000, 0}, true}}) {
        Ruled room(text);
        Owner owner;
        const LayerId root = room.layer(0, 0, 0, 0);
        const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
        room.desktop.setApp(window, "app");
        room.desktop.setLimits(window, {200, 150}, {});
        room.desktop.committed(owner);
        CHECK((owner.last("configure").size == asked));
        const Size own{across ? 1000.0f : 400.0f, across ? 300.0f : 800.0f};
        room.size(root, own.width, own.height);
        room.obey(owner, window);
        CHECK((owner.last("configure").size == own));
        CHECK(room.at(window, across ? 0 : 300, across ? 250 : 0, own.width, own.height));
    }
}

CASE("a rule remembers the size a window has had and not one it was only asked for")
{
    Ruled room("positionrule=4\nposition=100,50\nsizerule=4\nsize=500,350\n");
    Owner owner, framer;
    room.desktop.offerFrames(framer, {{0, 48, 0, 0}, 8, 20});
    const LayerId root = room.layer(0, 0, 400, 300);
    const WindowId window = room.desktop.open(owner, 1, root, WindowKind::Normal);
    room.desktop.setApp(window, "app");
    room.desktop.setFramed(window, true);
    room.desktop.committed(owner);
    CHECK(owner.last("configure").size.height == 302);
    room.size(root, 500, 302);
    CHECK(room.desktop.setFrame(framer, window, room.layer(0, 0, 500, 48)));
    room.obey(owner, window);
    CHECK(room.info(window).place.height == 350 && room.told().empty());

    room.desktop.setRect(window, {100, 50, 600, 450});
    CHECK(room.told().empty());
    room.size(root, 600, 402);
    room.obey(owner, window);
    CHECK((room.told() == Changes{{"a", "size", "600,450"}}));

    room.desktop.setFramed(window, false);
    CHECK(owner.last("configure").size.height == 402);
    CHECK(room.told().empty());
    room.desktop.closeWindow(window);
    CHECK(room.told().empty());
}

CASE("of two windows under one rule only the one that changes is remembered")
{
    Ruled room("aboverule=4\nshortcutrule=4\n");
    Owner one, two;
    const WindowId first = room.open(one), second = room.open(two);
    CHECK(room.told().empty());
    room.desktop.setState(first, KeptAbove, true);
    room.desktop.setWindowShortcut(second, "Meta+Y");
    CHECK((room.told() == Changes{{"a", "above", "true"}, {"a", "shortcut", "Meta+Y"}}));
    room.desktop.activate(first);
    CHECK(room.told().empty());
    room.desktop.activate(second);
    CHECK(room.told().empty());
}

CASE("a rule for now goes when the window closes")
{
    Ruled room("aboverule=6\nabove=true\nfullscreenrule=3\n");
    Owner owner, later;
    const WindowId window = room.open(owner);
    CHECK(room.states(window) & KeptAbove && room.told().empty());
    room.desktop.closeWindow(window);
    CHECK((room.told() == Changes{{"a", "aboverule", ""}}));
    CHECK(!(room.states(room.open(later)) & KeptAbove));
}

CASE("rule changes wait for a desk")
{
    Room room;
    Owner owner;
    room.desktop.setRules(forApp("aboverule=5\nabove=true\n"));
    const WindowId window = room.desktop.open(owner, 1, room.layer(0, 0, 400, 300), WindowKind::Normal);
    room.desktop.setApp(window, "app");
    room.obey(owner, window);
    room.desktop.publish();
    Watched watcher;
    room.desktop.watch(watcher);
    room.desktop.publish();
    CHECK((watcher.rules == Changes{{"a", "", ""}}));
    CHECK(watcher.known.at(window).states & KeptAbove);
    room.desktop.publish();
    CHECK(watcher.rules.size() == 1);
    room.desktop.unwatch(watcher);
}

CASE("new windows are put where the settings say")
{
    const auto placed = [](Placing placing, const std::string &rule = {}) {
        Ruled room(rule);
        room.desktop.setPlacing(placing);
        room.point(800, 700);
        Owner first, second;
        room.desktop.setRect(room.open(first, "elsewhere", {500, 400}), {0, 0, 500, 400});
        const WindowId window = room.open(second, "app", {300, 200});
        return *room.desktop.place(window);
    };
    CHECK((placed(Placing::Centred) == Rect{350, 300, 300, 200}));
    CHECK((placed(Placing::Smart) == Rect{500, 0, 300, 200}));
    CHECK((placed(Placing::Cornered) == Rect{0, 0, 300, 200}));
    CHECK((placed(Placing::UnderPointer) == Rect{650, 600, 300, 200}));
    CHECK((placed(Placing::Nowhere) == Rect{0, 0, 300, 200}));
    CHECK((placed(Placing::Maximising) == Rect{0, 0, 1000, 800}));
    CHECK((placed(Placing::OverParent) == Rect{350, 300, 300, 200}));
    const Rect scattered = placed(Placing::Random);
    CHECK(scattered.x >= 24 && scattered.y >= 48 && scattered.right() <= 1000 && scattered.bottom() <= 800);
    CHECK((placed(Placing::Centred, "placementrule=2\nplacement=6\n") == Rect{0, 0, 300, 200}));
    CHECK((placed(Placing::Centred, "placementrule=2\nplacement=9\n") == Rect{0, 0, 1000, 800}));
    CHECK((placed(Placing::Smart, "placementrule=2\nplacement=5\n") == Rect{350, 300, 300, 200}));
}

CASE("the clever placing leaves the least of other windows covered")
{
    Ruled room;
    room.desktop.setPlacing(Placing::Smart);
    Owner left, right, last;
    room.desktop.setRect(room.open(left, "l", {600, 800}), {0, 0, 600, 800});
    const WindowId other = room.open(right, "r", {400, 700});
    room.desktop.setRect(other, {600, 100, 400, 700});
    const WindowId window = room.open(last, "app", {400, 200});
    CHECK(room.at(window, 600, 0, 400, 200));
    room.desktop.closeWindow(window);
    room.desktop.setState(other, KeptAbove, true);
    Owner again;
    CHECK(room.at(room.open(again, "app", {400, 200}), 0, 0, 400, 200));
}

CASE("a dialog stays with its window unless a rule says otherwise")
{
    for (const bool ruled : {false, true}) {
        Ruled room(ruled ? "placementrule=2\nplacement=5\n" : "");
        room.desktop.setPlacing(Placing::Cornered);
        Owner owner, helper;
        const WindowId parent = room.open(owner, "elsewhere");
        room.desktop.setRect(parent, {0, 0, 400, 300});
        const WindowId dialog = room.desktop.open(helper, 9, room.roots[9] = room.layer(0, 0, 200, 100), WindowKind::Normal);
        room.desktop.setApp(dialog, "app");
        room.desktop.setParent(dialog, parent);
        room.obey(helper, dialog);
        CHECK(ruled ? room.at(dialog, 400, 350, 200, 100) : room.at(dialog, 100, 100, 200, 100));
    }
}

CASE("the place an old window asks for gives way to a rule")
{
    for (const bool ignored : {false, true}) {
        Ruled room(ignored ? "ignoregeometryrule=2\nignoregeometry=true\n" : "");
        Owner owner;
        const WindowId window = room.desktop.open(owner, 1, room.roots[1] = room.layer(0, 0, 400, 300), WindowKind::Normal);
        room.desktop.setApp(window, "app");
        room.desktop.askPlace(window, {{10, 20, 400, 300}, AskedX | AskedY});
        room.obey(owner, window);
        CHECK(ignored ? room.at(window, 300, 250, 400, 300) : room.at(window, 10, 20, 400, 300));
        room.desktop.askPlace(window, {{50, 60, 400, 300}, AskedX | AskedY});
        CHECK(ignored ? room.at(window, 300, 250, 400, 300) : room.at(window, 50, 60, 400, 300));
    }
}

CHECK_MAIN
