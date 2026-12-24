// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "check.h"
#include "server/desktop.h"

#include <algorithm>
#include <map>
#include <sstream>

using namespace kengine;

namespace
{
constexpr uint32_t leftButton = 0x110;

struct Told {
    std::string what;
    uint32_t serial = 0;
    uint64_t target = 0;
    Point at;
    Size size;
    uint32_t states = 0;
    uint32_t code = 0;
    std::vector<uint32_t> keys;
    float scale = 0;
};

class Owner : public WindowOwner
{
public:
    void configure(uint32_t window, uint32_t serial, Size size, uint32_t states, float scale) override
    {
        told.push_back({.what = "configure", .serial = serial, .target = window, .size = size, .states = states, .scale = scale});
    }
    void close(uint32_t window) override
    {
        told.push_back({.what = "close", .target = window});
    }
    void placed(uint32_t window, Point at) override
    {
        told.push_back({.what = "placed", .target = window, .at = at});
    }
    void bounds(uint32_t window, Size size) override
    {
        CHECK(window != 0);
        room = size;
    }
    uint32_t process() const override
    {
        return 77;
    }
    void pointerEnter(uint32_t serial, LayerId layer, Point at) override
    {
        told.push_back({.what = "enter", .serial = serial, .target = layer, .at = at});
    }
    void pointerLeave(uint32_t serial, LayerId layer) override
    {
        told.push_back({.what = "leave", .serial = serial, .target = layer});
    }
    void pointerMotion(Nanoseconds, Point at) override
    {
        told.push_back({.what = "motion", .at = at});
    }
    void pointerButton(uint32_t serial, Nanoseconds, uint32_t button, bool pressed) override
    {
        told.push_back({.what = pressed ? "press" : "release", .serial = serial, .code = button});
    }
    void pointerAxis(Nanoseconds, bool, float, int32_t steps, uint32_t) override
    {
        told.push_back({.what = "axis", .code = static_cast<uint32_t>(steps)});
    }
    void keyboardEnter(uint32_t serial, uint32_t window, const std::vector<uint32_t> &keys) override
    {
        told.push_back({.what = "focus", .serial = serial, .target = window, .keys = keys});
    }
    void keyboardLeave(uint32_t serial, uint32_t window) override
    {
        told.push_back({.what = "blur", .serial = serial, .target = window});
    }
    void key(uint32_t serial, Nanoseconds, uint32_t code, bool pressed) override
    {
        told.push_back({.what = pressed ? "key down" : "key up", .serial = serial, .code = code});
    }
    void modifiers(uint32_t, const Modifiers &modifiers) override
    {
        told.push_back({.what = "modifiers", .code = modifiers.depressed});
    }
    void overheardKey(uint32_t, Nanoseconds, uint32_t code, bool pressed) override
    {
        told.push_back({.what = pressed ? "hears down" : "hears up", .code = code});
    }
    void overheardModifiers(uint32_t, const Modifiers &modifiers) override
    {
        told.push_back({.what = "hears modifiers", .code = modifiers.depressed});
    }
    void overheardButton(uint32_t, Nanoseconds, uint32_t button, bool pressed) override
    {
        told.push_back({.what = pressed ? "hears press" : "hears release", .code = button});
    }
    void touchDown(uint32_t serial, Nanoseconds, LayerId layer, int32_t finger, Point at) override
    {
        told.push_back({.what = "touch", .serial = serial, .target = layer, .at = at, .code = static_cast<uint32_t>(finger)});
    }
    void touchMotion(Nanoseconds, int32_t finger, Point at) override
    {
        told.push_back({.what = "slide", .at = at, .code = static_cast<uint32_t>(finger)});
    }
    void touchUp(uint32_t serial, Nanoseconds, int32_t finger) override
    {
        told.push_back({.what = "lift", .serial = serial, .code = static_cast<uint32_t>(finger)});
    }
    void touchCancel() override
    {
        told.push_back({.what = "cancel"});
    }

    std::string list() const
    {
        std::ostringstream text;
        for (const Told &one : told) {
            if (one.what != "modifiers") {
                text << (text.tellp() > 0 ? ", " : "") << one.what;
            }
        }
        return text.str();
    }
    size_t count(const std::string &what) const
    {
        return static_cast<size_t>(std::ranges::count(told, what, &Told::what));
    }
    const Told &last(const std::string &what) const
    {
        static const Told none;
        for (auto one = told.rbegin(); one != told.rend(); ++one) {
            if (one->what == what) {
                return *one;
            }
        }
        return none;
    }

    std::vector<Told> told;
    Size room;
};

struct Room {
    Room()
        : desktop([] { }, [this] { return now; })
    {
        desktop.addScreen({1, {0, 0, 1000, 800}, 1, 60000});
    }

    LayerId layer(float x, float y, float width, float height, std::optional<LayerId> parent = std::nullopt)
    {
        const LayerId id = LayerId{7} << 32 | ++layers;
        desktop.scene().create(id);
        desktop.scene().apply({SetProperty{id, Property::X, x}, SetProperty{id, Property::Y, y}, SetProperty{id, Property::Width, width},
                               SetProperty{id, Property::Height, height}, SetColor{id, {1, 1, 1, 1}}, SetParent{id, parent}},
                              now);
        return id;
    }
    void size(LayerId id, float width, float height)
    {
        desktop.scene().apply({SetProperty{id, Property::Width, width}, SetProperty{id, Property::Height, height}}, now);
    }
    void obey(Owner &owner, WindowId window)
    {
        desktop.acknowledge(window, owner.last("configure").serial);
        desktop.committed(owner);
    }
    WindowId window(Owner &owner, LayerId root, uint32_t object = 1)
    {
        const WindowId id = desktop.open(owner, object, root, WindowKind::Normal);
        obey(owner, id);
        return id;
    }
    void point(float x, float y)
    {
        Rect all;
        for (const auto &[name, screen] : desktop.screens()) {
            all = all.united(screen.area);
        }
        desktop.pointerPlaced(now, (x - all.x) / all.width, (y - all.y) / all.height);
    }
    void press()
    {
        desktop.pointerButton(now, leftButton, true);
    }
    void release()
    {
        desktop.pointerButton(now, leftButton, false);
    }
    bool at(WindowId window, float x, float y, float width, float height) const
    {
        const std::optional<Rect> place = desktop.place(window);
        if (!place) {
            return false;
        }
        const bool same = std::abs(place->x - x) < 0.01f && std::abs(place->y - y) < 0.01f && std::abs(place->width - width) < 0.01f && std::abs(place->height - height) < 0.01f;
        if (!same) {
            std::cerr << "the window is at " << place->x << ' ' << place->y << ' ' << place->width << ' ' << place->height << '\n';
        }
        return same;
    }

    Nanoseconds now = 1000000000;
    uint32_t layers = 0;
    Desktop desktop;
};

struct FramedRoom : Room {
    FramedRoom()
    {
        desktop.offerFrames(framer, {{0, 48, 0, 0}, 8, 20});
    }
    WindowId framed(Owner &owner, LayerId root, uint32_t object = 1)
    {
        const WindowId id = desktop.open(owner, object, root, WindowKind::Normal);
        desktop.setFramed(id, true);
        obey(owner, id);
        return id;
    }
    LayerId bar(WindowId window)
    {
        const LayerId id = layer(5, 6, 10, 10);
        CHECK(desktop.setFrame(framer, window, id));
        return id;
    }

    Owner framer;
};

class Watched final : public DeskWatcher
{
public:
    void windowChanged(WindowId window, const WindowInfo *before, const WindowInfo &now) override
    {
        opened += before ? 0 : 1;
        known.insert_or_assign(window, now);
    }
    void windowClosed(WindowId window) override
    {
        known.erase(window);
    }
    void stackChanged(const std::vector<WindowId> &order) override
    {
        stack = order;
    }
    void desktopShown(bool on) override
    {
        desktop = on;
    }
    void activeScreenChanged(uint32_t screen) override
    {
        active = screen;
    }
    void roomChanged(uint32_t screen, const Rect &room) override
    {
        rooms[screen] = room;
    }
    void menuWanted(WindowId window, Point at) override
    {
        menus.emplace_back(window, at);
    }
    void outlineChanged(WindowId window, const Rect &place) override
    {
        outline = {window, place};
    }
    void launching(std::string_view app) override
    {
        launches.emplace_back(app, known.size());
    }
    void desktopsChanged(const std::vector<VirtualDesktopInfo> &, uint32_t, std::string_view now) override
    {
        current = now;
    }
    void currentDesktopChanged(std::string_view now) override
    {
        current = now;
    }
    void screenEdge(uint32_t border, bool touch) override
    {
        edges.emplace_back(border, touch);
    }
    void tilePulled(uint32_t tile, uint32_t sides, Point to) override
    {
        pulls.emplace_back(tile, sides, to.x, to.y);
    }
    void ruleChanged(const RuleChange &change) override
    {
        rules.push_back(change);
    }
    std::string current;
    std::vector<RuleChange> rules;
    std::vector<std::tuple<uint32_t, uint32_t, float, float>> pulls;
    std::vector<std::pair<uint32_t, bool>> edges;
    std::vector<std::pair<std::string, size_t>> launches;
    std::map<uint32_t, Rect> rooms;
    std::pair<WindowId, Rect> outline;
    std::map<WindowId, WindowInfo> known;
    std::vector<WindowId> stack;
    std::vector<std::pair<WindowId, Point>> menus;
    int opened = 0;
    uint32_t active = 0;
    bool desktop = false;
};
}
