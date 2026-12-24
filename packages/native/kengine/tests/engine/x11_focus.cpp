// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "room.h"
#include "settings.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace
{
constexpr uint32_t start = 5'000'000;

RuleBook forApp(const std::string &app, const std::string &text)
{
    const auto file = std::filesystem::temp_directory_path() / ("x11-focus-" + std::to_string(getpid()));
    std::ofstream(file) << "[General]\nrules=a\n[a]\nwmclass=" + app + "\nwmclassmatch=1\n" + text;
    RuleBook made = RuleBook::read(Settings::read({file}));
    std::filesystem::remove(file);
    return made;
}

struct Old : Room {
    Old()
    {
        desktop.watch(watcher);
    }
    ~Old()
    {
        desktop.unwatch(watcher);
    }
    WindowId open(const std::string &app, std::optional<UserTime> time, WindowType type = WindowType::Normal, WindowId parent = 0, const std::string &home = {})
    {
        const uint32_t object = ++objects;
        const WindowId id = desktop.open(owner, object, layer(0, 0, 400, 300), WindowKind::Normal);
        if (time) {
            desktop.setUserTime(id, *time);
        }
        desktop.setApp(id, app);
        desktop.setProcess(id, 100 + static_cast<uint32_t>(app.front()));
        desktop.setManner(id, type, 0);
        if (parent) {
            desktop.setParent(id, parent);
        }
        if (!home.empty()) {
            desktop.setWindowDesktops(id, {home});
        }
        obey(owner, id);
        return id;
    }
    bool calls(WindowId id)
    {
        desktop.publish();
        return watcher.known.at(id).states & DemandsAttention;
    }
    std::vector<WindowId> stack()
    {
        desktop.publish();
        return watcher.stack;
    }

    Owner owner;
    Watched watcher;
    uint32_t objects = 0;
};
}

CHECK_MAIN

CASE("an X11 window that was asked for before the last use of the active one opens under it and calls")
{
    Old room;
    const WindowId first = room.open("editor", UserTime{start, start});
    CHECK(room.desktop.focused() == first);
    const WindowId late = room.open("other", UserTime{start - 1, start + 50});
    CHECK(room.desktop.focused() == first && room.calls(late) && room.stack() == (std::vector{late, first}));
    const WindowId fresh = room.open("third", UserTime{start, start});
    CHECK(room.desktop.focused() == fresh && !room.calls(fresh) && room.stack().back() == fresh);
}

CASE("a window that asks not to get the keys does not get them, whoever is active")
{
    Old room;
    const WindowId silent = room.open("editor", UserTime{0, start});
    CHECK(!room.desktop.focused() && room.calls(silent));
    const WindowId wayland = room.open("panel", std::nullopt);
    CHECK(room.desktop.focused() == wayland);
    const WindowId again = room.open("panel", UserTime{0, start});
    CHECK(room.desktop.focused() == wayland && room.calls(again) && room.stack() == (std::vector{silent, again, wayland}));
}

CASE("beside a Wayland window every X11 window that wants the keys gets them")
{
    Old room;
    const WindowId wayland = room.open("panel", std::nullopt);
    CHECK(room.desktop.focused() == wayland);
    const WindowId old = room.open("editor", UserTime{1, 1});
    CHECK(room.desktop.focused() == old);
}

CASE("windows of the active program get the keys whatever their time is")
{
    Old room;
    const WindowId main = room.open("editor", UserTime{start, start});
    const WindowId second = room.open("editor", UserTime{start - 5000, start});
    CHECK(room.desktop.focused() == second);
    const WindowId dialog = room.open("helper", UserTime{start - 9000, start}, WindowType::Dialog, main);
    CHECK(room.desktop.focused() != dialog);
    const WindowId child = room.open("helper", UserTime{start - 9000, start}, WindowType::Dialog, second);
    CHECK(room.desktop.focused() == child);
}

CASE("without a time the first window of a program counts from when it was made, and further ones wait")
{
    Old room;
    const WindowId active = room.open("editor", UserTime{start, start});
    const WindowId splash = room.open("viewer", UserTime{noUserTime, start + 1}, WindowType::Splash);
    CHECK(room.desktop.focused() == active && !room.calls(splash));
    const WindowId viewer = room.open("viewer", UserTime{noUserTime, start + 1});
    CHECK(room.desktop.focused() == viewer);
    room.desktop.activate(active);
    const WindowId further = room.open("viewer", UserTime{noUserTime, activationTimestamp() + 1000});
    CHECK(room.desktop.focused() == active && room.calls(further));
    const WindowId unknown = room.open("player", UserTime{});
    CHECK(room.desktop.focused() == unknown);
}

CASE("the desktop of an X11 window is only visited when it may have the keys")
{
    Old room;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    const WindowId active = room.open("editor", UserTime{start, start}, WindowType::Normal, 0, "one");
    const WindowId late = room.open("other", UserTime{start - 1, start}, WindowType::Normal, 0, "two");
    room.stack();
    CHECK(room.watcher.current == "one" && room.desktop.focused() == active && room.calls(late));
    const WindowId fresh = room.open("third", UserTime{start + 1, start}, WindowType::Normal, 0, "two");
    room.stack();
    CHECK(room.watcher.current == "two" && room.desktop.focused() == fresh);
}

CASE("utility windows of X11 come up without the keys and without calling")
{
    Old room;
    const WindowId active = room.open("editor", UserTime{start, start});
    const WindowId tools = room.open("editor", UserTime{start + 1, start}, WindowType::Utility);
    CHECK(room.desktop.focused() == active && !room.calls(tools) && room.stack().back() == tools);
}

CASE("a window asks for the keys with a time, or a tool asks for it")
{
    Old room;
    const WindowId first = room.open("editor", UserTime{start, start});
    const WindowId second = room.open("other", UserTime{start + 10, start});
    CHECK(room.desktop.focused() == second);
    room.desktop.requestX11Activation(first, start + 9, false);
    CHECK(room.desktop.focused() == second && room.calls(first) && room.stack().back() == second);
    room.desktop.requestX11Activation(first, 0, false);
    CHECK(room.desktop.focused() == second);
    room.desktop.setUserTime(first, {start + 10, start});
    room.desktop.requestX11Activation(first, 0, false);
    CHECK(room.desktop.focused() == first && !room.calls(first) && room.stack().back() == first);
    room.desktop.requestX11Activation(second, 1, true);
    CHECK(room.desktop.focused() == second);
    room.desktop.requestX11Activation(first, start + 11, false);
    CHECK(room.desktop.focused() == second && room.calls(first));
    room.desktop.requestX11Activation(first, activationTimestamp() + 1000, false);
    CHECK(room.desktop.focused() == first);
}

CASE("the time of use only goes forward, and 0 means now")
{
    Old room;
    const WindowId first = room.open("editor", UserTime{start, start});
    room.desktop.setUserTime(first, {start - 100, start});
    room.desktop.setUserTime(first, {noUserTime, start});
    const WindowId late = room.open("other", UserTime{start - 1, start});
    CHECK(room.desktop.focused() == first);
    room.desktop.setUserTime(late, {0, start});
    room.desktop.requestX11Activation(late, 0, false);
    CHECK(room.desktop.focused() == late);
}

CASE("raising is asked with the time of the window")
{
    Old room;
    const WindowId low = room.open("editor", UserTime{start, start});
    const WindowId high = room.open("other", UserTime{start + 10, start});
    room.desktop.askOrder(low, StackOrder::Above, 0, StackAsker::Application);
    CHECK(room.stack().back() == high && room.calls(low));
    room.desktop.setUserTime(low, {start + 10, start});
    room.desktop.askOrder(low, StackOrder::Above, 0, StackAsker::Application);
    CHECK(room.stack().back() == low && room.desktop.focused() == high);
    const WindowId wayland = room.open("panel", std::nullopt);
    room.desktop.askOrder(high, StackOrder::Above, 0, StackAsker::Application);
    CHECK(room.stack().back() == high && room.desktop.focused() == wayland);
}

CASE("the level of protection opens, narrows and closes the way to the keys")
{
    const auto opens = [](uint32_t guard, UserTime time, const std::string &app = "other") {
        Old room;
        const WindowId active = room.open("editor", UserTime{start, start});
        room.desktop.setManners({.guard = guard});
        const WindowId next = room.open(app, time);
        CHECK(room.desktop.focused() == next || (room.desktop.focused() == active && room.calls(next)));
        return room.desktop.focused() == next;
    };
    const UserTime early{start - 1, start};
    const UserTime late{start + 1, start};
    CHECK(opens(0, early) && !opens(0, {0, start}));
    CHECK(!opens(1, early) && opens(1, late) && opens(1, {}));
    CHECK(!opens(2, early) && opens(2, late) && !opens(2, {}) && opens(2, {}, "editor"));
    CHECK(!opens(3, late) && opens(3, early, "editor"));
    CHECK(!opens(4, late) && !opens(4, late, "editor"));
}

CASE("on the strictest level new Wayland windows wait too")
{
    Old room;
    room.desktop.setManners({.guard = 3});
    const WindowId first = room.open("panel", std::nullopt);
    CHECK(room.desktop.focused() == first);
    room.desktop.setManners({.guard = 4});
    const WindowId second = room.open("other", std::nullopt);
    CHECK(room.desktop.focused() == first && !room.calls(second) && room.stack().back() == second);
}

CASE("rules set the protection of one program")
{
    Old room;
    room.desktop.setRules(forApp("editor", "fpplevel=3\nfpplevelrule=2\n"));
    const WindowId active = room.open("editor", UserTime{start, start});
    const WindowId dialog = room.open("editor", UserTime{start - 1, start});
    CHECK(room.desktop.focused() == active && room.calls(dialog));
    const WindowId late = room.open("other", UserTime{start + 1, start});
    CHECK(room.desktop.focused() == late);

    room.desktop.setRules(forApp("viewer", "fsplevel=0\nfsplevelrule=2\n"));
    const WindowId viewer = room.open("viewer", UserTime{start - 1000, start});
    CHECK(room.desktop.focused() == viewer);
    room.desktop.setRules(forApp("viewer", "fsplevel=4\nfsplevelrule=2\n"));
    room.desktop.activate(late);
    CHECK(room.desktop.focused() == late);
    const WindowId never = room.open("viewer", UserTime{activationTimestamp() + 1000, start});
    CHECK(room.desktop.focused() == late && room.calls(never));
}
