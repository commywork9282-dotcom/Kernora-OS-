// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "room.h"
#include "settings.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace kengine;

namespace
{
constexpr uint32_t rightButton = 0x111;
constexpr uint32_t middleButton = 0x112;
constexpr uint32_t sideButton = 0x113;
constexpr uint32_t altHeld = 1 << 3;
constexpr uint32_t metaHeld = 1 << 6;
constexpr Nanoseconds millisecond = 1'000'000;

Manners from(const std::string &content)
{
    const auto file = std::filesystem::temp_directory_path() / ("kengine-manners-" + std::to_string(getpid()));
    std::ofstream(file) << content;
    const Manners result = Manners::read(Settings::read({file.string()}));
    std::filesystem::remove(file);
    return result;
}

struct Pair : FramedRoom {
    Pair()
    {
        desktop.watch(watcher);
        below = framed(owner, layer(0, 0, 300, 200), 1);
        lowerBar = bar(below);
        above = framed(owner, layer(0, 0, 300, 200), 2);
        upperBar = bar(above);
        desktop.setPlace(below, {100, 100});
        desktop.setPlace(above, {300, 200});
        point(900, 700);
        CHECK(front() == above && desktop.focused() == above);
        owner.told.clear();
        framer.told.clear();
    }
    ~Pair()
    {
        desktop.unwatch(watcher);
    }
    Told asked(uint32_t object) const
    {
        const auto known = std::ranges::find_if(owner.told.rbegin(), owner.told.rend(), [&](const Told &one) { return one.what == "configure" && one.target == object; });
        return known == owner.told.rend() ? Told{} : *known;
    }
    void agree()
    {
        desktop.acknowledge(below, asked(1).serial);
        desktop.acknowledge(above, asked(2).serial);
        desktop.committed(owner);
    }
    WindowId front()
    {
        desktop.publish();
        return watcher.stack.back();
    }
    void click(uint32_t button = leftButton)
    {
        desktop.pointerButton(now, button, true);
        desktop.pointerButton(now, button, false);
    }
    void hold(uint32_t keys)
    {
        desktop.setModifiers({.depressed = keys});
    }
    void turn(float value, int32_t steps = 120)
    {
        desktop.pointerAxis(now, false, value, value < 0 ? -steps : steps, 0);
    }
    void pressBar(WindowId window, uint32_t button = leftButton)
    {
        desktop.pressBar(framer, window, button, 1, {0, 0});
    }
    void wait(Nanoseconds time)
    {
        now += time;
        desktop.publish();
    }
    uint32_t states(WindowId window)
    {
        desktop.publish();
        return watcher.known[window].states;
    }
    float opacity(WindowId window)
    {
        desktop.publish();
        return watcher.known[window].opacity;
    }
    std::string desktopsOf(WindowId window)
    {
        desktop.publish();
        std::string text;
        for (const std::string &one : watcher.known[window].desktops) {
            text += one + " ";
        }
        return text;
    }

    Owner owner;
    Watched watcher;
    WindowId below = 0;
    WindowId above = 0;
    LayerId lowerBar = 0;
    LayerId upperBar = 0;
};
}

CHECK_MAIN

CASE("without settings everything is as usual, and nonsense changes nothing but the act it stands for")
{
    CHECK(from("") == Manners{});
    CHECK(from("[Windows]\nFocusPolicy=Whatever\nAutoRaiseInterval=-5\nDelayFocusInterval=1e9\nActivationDesktopPolicy=7\n[MouseBindings]\nCommandAllWheel=Dance\n") == Manners{});
    const Manners odd = from("[MouseBindings]\nCommandWindow2=Dance\nCommandActiveTitlebar1=Shade\n");
    CHECK(odd.inside[1] == Act::Nothing && odd.activeBar[0] == Act::Nothing);
    CHECK(odd.inside[0] == Act::ActivatePassRaiseLater && odd.inactiveBar[0] == Act::ActivateRaise);
}

CASE("the rules for large windows and for moving are read")
{
    const Manners read = from("[Windows]\nBorderlessMaximizedWindows=true\nInteractiveWindowMoveEnabled=false\n");
    CHECK(read == (Manners{.bareWhenLarge = true, .movable = false}));
}

CASE("the acts of the mouse are read by the names of KWin in any case")
{
    const Manners manners = from("[MouseBindings]\nCommandWindow1=Activate, raise and pass click\nCommandWindow2=ACTIVATE\nCommandWindow3=activate and raise\n"
                                 "CommandWindowWheel=Activate and scroll\nCommandAllKey=Alt\nCommandAll1=Resize\nCommandAll2=Minimize\nCommandAll3=Decrease opacity\n"
                                 "CommandAllWheel=Change Opacity\nCommandTitlebarWheel=Previous/Next Desktop\nCommandActiveTitlebar1=Lower\nCommandActiveTitlebar2=Close\n"
                                 "CommandActiveTitlebar3=Nothing\nCommandInactiveTitlebar1=Activate\nCommandInactiveTitlebar2=Toggle raise and lower\n"
                                 "CommandInactiveTitlebar3=Activate and lower\n");
    CHECK((manners.inside == Manners::Buttons{Act::ActivateRaisePass, Act::Activate, Act::ActivateRaise}));
    CHECK(manners.insideWheel == Act::ActivatePass && manners.heldByAlt);
    CHECK((manners.held == Manners::Buttons{Act::Resize, Act::Minimise, Act::LessOpaque}));
    CHECK((manners.heldWheel == Turning{Act::MoreOpaque, Act::LessOpaque}));
    CHECK((manners.barWheel == Turning{Act::PreviousDesktop, Act::NextDesktop}));
    CHECK((manners.activeBar == Manners::Buttons{Act::Lower, Act::Close, Act::Nothing}));
    CHECK((manners.inactiveBar == Manners::Buttons{Act::Activate, Act::RaiseOrLower, Act::ActivateLower}));
}

CASE("the focus rules are read by name and by number, and raising by itself needs the mouse")
{
    const Manners named = from("[Windows]\nFocusPolicy=FocusUnderMouse\nAutoRaise=true\nAutoRaiseInterval=0\nDelayFocusInterval=120\nClickRaise=false\n"
                               "NextFocusPrefersMouse=true\nActivationDesktopPolicy=BringToCurrentDesktop\n");
    CHECK(named.focusing == Focusing::UnderMouse && !named.reasonable());
    CHECK(named.raisesItself && named.clickRaises && named.raiseAfter == 0 && named.focusAfter == 120 * millisecond);
    CHECK(named.nextUnderPointer && named.elsewhere == Elsewhere::BringHere);
    const Manners numbered = from("[Windows]\nFocusPolicy=1\nClickRaise=false\n");
    CHECK(numbered.focusing == Focusing::FollowsMouse && numbered.reasonable() && !numbered.clickRaises);
    CHECK(!from("[Windows]\nAutoRaise=true\n").raisesItself);
}

CASE("a click inside an inactive window does what its button is set to")
{
    Pair room;
    const auto start = [&](Act act) {
        room.desktop.setManners({.inside = {act, Act::ActivatePass, act}});
        room.point(900, 700);
        room.desktop.activate(room.above);
        room.point(150, 150);
        room.owner.told.clear();
    };
    for (const uint32_t button : {leftButton, rightButton}) {
        start(Act::ActivateRaisePass);
        room.desktop.pointerButton(room.now, button, true);
        CHECK(room.front() == room.below && room.desktop.focused() == room.below && room.owner.count("press") == 1);
        room.desktop.pointerButton(room.now, button, false);

        start(Act::ActivateRaise);
        room.click(button);
        CHECK(room.front() == room.below && room.desktop.focused() == room.below);
        CHECK(room.owner.count("press") == 0 && room.owner.count("release") == 0);
        room.click(button);
        CHECK(room.owner.count("press") == 1 && room.owner.count("release") == 1);

        start(Act::Activate);
        room.click(button);
        CHECK(room.front() == room.above && room.desktop.focused() == room.below && room.owner.count("press") == 0);

        start(Act::ActivatePass);
        room.click(button);
        CHECK(room.front() == room.above && room.desktop.focused() == room.below && room.owner.count("press") == 1);
    }
    start(Act::ActivateRaise);
    room.click(sideButton);
    CHECK(room.front() == room.above && room.desktop.focused() == room.below && room.owner.count("press") == 1);
}

CASE("a window without keys gets a click that would only activate it, when nothing covers it")
{
    Pair room;
    room.desktop.setManners({.inside = {Act::ActivateRaise, Act::Activate, Act::Nothing}});
    room.desktop.setKeys(room.below, Keys::Never);
    room.point(150, 150);
    room.click(middleButton);
    CHECK(room.owner.count("press") == 1 && room.desktop.focused() == room.above);
    room.click();
    CHECK(room.owner.count("press") == 1 && room.front() == room.below);
    room.click();
    CHECK(room.owner.count("press") == 2);
}

CASE("a finger clicks like the left button")
{
    Pair room;
    room.desktop.setManners({.inside = {Act::ActivateRaise, Act::ActivatePass, Act::ActivatePass}});
    room.desktop.touchDown(room.now, 0, 0.15f, 0.2f);
    room.desktop.touchUp(room.now, 0);
    CHECK(room.front() == room.below && room.desktop.focused() == room.below);
    CHECK(room.owner.count("touch") == 0 && room.owner.count("lift") == 0);
    room.desktop.touchDown(room.now, 0, 0.15f, 0.2f);
    room.desktop.touchUp(room.now, 0);
    CHECK(room.owner.count("touch") == 1 && room.owner.count("lift") == 1);
}

CASE("a pen clicks like the left button, and its buttons like the middle and the right one")
{
    Pair room;
    room.desktop.watchTablets(room.owner);
    room.desktop.tabletDevice({.id = 4, .group = 1, .kind = TabletPenDevice});
    room.desktop.tabletTool({.id = 3, .device = 4});
    const auto pen = [&](TabletPhase phase, uint32_t code = 0, bool pressed = false) {
        room.desktop.tabletInput({.device = 4, .tool = 3, .phase = phase, .point = {0.15f, 0.2f}, .code = code, .pressed = pressed});
    };
    const auto again = [&] {
        room.desktop.activate(room.above);
        CHECK(room.front() == room.above);
    };
    pen(TabletPhase::ProximityIn);
    pen(TabletPhase::Down);
    CHECK(room.desktop.focused() == room.below && room.front() == room.above);
    pen(TabletPhase::Up);
    CHECK(room.front() == room.below);
    again();
    room.desktop.setManners({.inside = {Act::ActivatePass, Act::Raise, Act::ActivateRaise}});
    pen(TabletPhase::Button, 0x14b, true);
    pen(TabletPhase::Button, 0x14b, false);
    CHECK(room.front() == room.below && room.desktop.focused() == room.above);
    again();
    pen(TabletPhase::Button, 0x14c, true);
    pen(TabletPhase::Button, 0x14c, false);
    CHECK(room.front() == room.below && room.desktop.focused() == room.below);
    again();
    pen(TabletPhase::Down);
    pen(TabletPhase::Up);
    CHECK(room.front() == room.above && room.desktop.focused() == room.below);
}

CASE("clicks do not raise the active window when that is switched off")
{
    Pair room;
    room.desktop.setManners({.clickRaises = false, .inside = {Act::ActivatePass, Act::ActivatePass, Act::ActivatePass}});
    room.point(150, 150);
    room.click();
    room.click();
    CHECK(room.desktop.focused() == room.below && room.front() == room.above);
    CHECK(room.owner.count("press") == 2);
}

CASE("the held key and a button do what they are set to, with Alt instead of Meta when that is chosen")
{
    Pair room;
    room.desktop.setManners({.heldByAlt = true, .held = {Act::Minimise, Act::MoreOpaque, Act::LessOpaque}});
    room.point(150, 150);
    room.hold(metaHeld);
    room.click(rightButton);
    CHECK(room.owner.count("press") == 1 && room.opacity(room.below) == 1);
    room.hold(altHeld);
    room.click(rightButton);
    room.click(rightButton);
    NEAR(room.opacity(room.below), 0.8, 0.001);
    room.click(middleButton);
    NEAR(room.opacity(room.below), 0.9, 0.001);
    for (int each = 0; each < 12; ++each) {
        room.click(rightButton);
    }
    NEAR(room.opacity(room.below), 0.1, 0.001);
    CHECK(room.owner.count("press") == 1);
    room.click();
    CHECK(room.states(room.below) & Minimised);
    CHECK(room.owner.count("press") == 1 && room.owner.count("release") == 1);
}

CASE("moving can also start with activating")
{
    Pair room;
    room.desktop.setManners({.inside = {Act::ActivateRaiseMove, Act::ActivatePass, Act::Resize}});
    room.point(150, 150);
    room.press();
    CHECK(room.front() == room.below && room.desktop.focused() == room.below);
    room.point(170, 165);
    CHECK(room.at(room.below, 120, 163, 300, 200));
    room.release();
    room.point(200, 600);
    room.desktop.activate(room.above);
    room.point(130, 170);
    room.desktop.pointerButton(room.now, rightButton, true);
    room.agree();
    room.point(120, 160);
    room.agree();
    CHECK(room.asked(1).size.width == 310 && room.asked(1).size.height == 210);
    room.desktop.pointerButton(room.now, rightButton, false);
    CHECK(room.owner.count("press") == 0);
}

CASE("the wheel with the held key acts on the window and is not told to it")
{
    Pair room;
    room.desktop.setManners({.heldWheel = {Act::Above, Act::Below}});
    room.point(150, 150);
    room.turn(-15);
    CHECK(room.owner.count("axis") == 1);
    room.hold(metaHeld);
    room.turn(-15);
    CHECK(room.states(room.below) & KeptAbove);
    room.turn(15);
    CHECK(!(room.states(room.below) & (KeptAbove | KeptBelow)));
    room.turn(15);
    CHECK(room.states(room.below) & KeptBelow);
    room.turn(-15);
    CHECK(!(room.states(room.below) & (KeptAbove | KeptBelow)));
    room.desktop.pointerAxis(room.now, true, 15, 120, 0);
    CHECK(room.owner.count("axis") == 2);
    room.desktop.setManners({.heldWheel = {Act::Raise, Act::Lower}});
    room.turn(-15);
    CHECK(room.front() == room.below && room.desktop.focused() == room.above);
    room.turn(15);
    CHECK(room.front() == room.above);
    room.hold(0);
    CHECK(room.owner.count("axis") == 2);
}

CASE("the wheel inside an inactive window can activate it first")
{
    Pair room;
    room.desktop.setManners({.insideWheel = Act::ActivateRaisePass});
    room.point(150, 150);
    room.turn(15);
    CHECK(room.front() == room.below && room.desktop.focused() == room.below && room.owner.count("axis") == 1);
}

CASE("a whole notch of the wheel over a title bar does its act once")
{
    Pair room;
    room.desktop.setManners({.barWheel = {Act::Maximise, Act::Restore}});
    room.point(320, 220);
    CHECK(room.framer.last("enter").target == room.upperBar);
    room.turn(-5, 40);
    room.turn(-5, 40);
    CHECK(!(room.states(room.above) & Maximised));
    room.turn(-5, 40);
    CHECK(room.states(room.above) & Maximised);
    room.turn(6, 0);
    CHECK(room.states(room.above) & Maximised);
    room.turn(9.5f, 0);
    CHECK(!(room.states(room.above) & Maximised));
    CHECK(room.framer.count("axis") == 0);
}

CASE("a press on a title bar does what is set for active and for inactive windows")
{
    Pair room;
    room.pressBar(room.below);
    CHECK(room.front() == room.below && room.desktop.focused() == room.below);
    room.desktop.setManners({.activeBar = {Act::Lower, Act::Close, Act::Nothing}, .inactiveBar = {Act::Activate, Act::ActivateLower, Act::Raise}});
    room.point(320, 230);
    room.pressBar(room.below);
    CHECK(room.front() == room.above && room.desktop.focused() == room.above);
    room.pressBar(room.below, rightButton);
    CHECK(room.front() == room.below && room.desktop.focused() == room.above);
    room.pressBar(room.below);
    CHECK(room.front() == room.below && room.desktop.focused() == room.below);
    room.pressBar(room.above, middleButton);
    CHECK(room.front() == room.below && room.desktop.focused() == room.above);
    CHECK(room.owner.count("close") == 0);
    room.pressBar(room.above, middleButton);
    CHECK(room.owner.count("close") == 1 && room.owner.last("close").target == 2);
    room.desktop.pressBar(room.owner, room.above, middleButton, 1, {0, 0});
    room.pressBar(999, middleButton);
    CHECK(room.owner.count("close") == 1);
}

CASE("a bar that takes no keys counts as active, and a press for the menu does not pull the window")
{
    Pair room;
    room.desktop.setManners({.activeBar = {Act::Menu, Act::Nothing, Act::Menu}, .inactiveBar = {Act::ActivateRaise, Act::Nothing, Act::Nothing}});
    room.desktop.setKeys(room.below, Keys::Never);
    room.point(120, 120);
    room.press();
    const uint32_t serial = room.framer.last("press").serial;
    room.desktop.pressBar(room.framer, room.below, leftButton, serial, {120, 120});
    CHECK(room.watcher.menus.size() == 1 && room.watcher.menus.front() == std::pair(room.below, Point{120, 120}));
    CHECK(room.front() == room.above);
    CHECK(!room.desktop.beginMove(room.framer, room.below, serial));
    room.release();
    room.point(320, 220);
    room.press();
    room.desktop.setManners({});
    room.desktop.pressBar(room.framer, room.above, leftButton, room.framer.last("press").serial, {320, 220});
    CHECK(room.desktop.beginMove(room.framer, room.above, room.framer.last("press").serial));
    room.release();
}

CASE("the menu raises the active window first")
{
    Pair room;
    room.pressBar(room.below, rightButton);
    CHECK(room.front() == room.above && room.watcher.menus.size() == 1);
    room.desktop.setManners({.inside = {Act::ActivatePass, Act::ActivatePass, Act::ActivatePass}});
    room.point(150, 150);
    room.click();
    CHECK(room.front() == room.above && room.desktop.focused() == room.below);
    room.pressBar(room.below, rightButton);
    CHECK(room.front() == room.below && room.watcher.menus.size() == 2);
}

CASE("beside the edge the buttons do what they do on the title bar, and only a pull that is wanted resizes")
{
    Pair room;
    room.desktop.setManners({.inactiveBar = {Act::Activate, Act::Lower, Act::ActivateRaise}});
    room.point(95, 200);
    room.press();
    CHECK(room.front() == room.above && room.desktop.focused() == room.below);
    room.point(75, 200);
    room.agree();
    CHECK(room.asked(1).size.width == 320);
    room.release();
    room.desktop.activate(room.above);
    room.now += 1000 * millisecond;
    room.desktop.setManners({.inactiveBar = {Act::Minimise, Act::Nothing, Act::Nothing}});
    room.owner.told.clear();
    room.point(500, 700);
    const std::optional<Rect> place = room.desktop.place(room.below);
    room.point(place->x - 5, 200);
    room.press();
    CHECK(room.states(room.below) & Minimised);
    room.release();
}

CASE("the keys follow the mouse after a while, but not through a title bar, a panel or the desktop")
{
    Pair room;
    room.desktop.setManners({.focusing = Focusing::FollowsMouse, .focusAfter = 200 * millisecond});
    room.point(150, 150);
    room.wait(199 * millisecond);
    CHECK(room.desktop.focused() == room.above && room.desktop.waiting());
    room.point(160, 150);
    room.wait(millisecond);
    CHECK(room.desktop.focused() == room.below && room.front() == room.above);
    room.wait(0);
    CHECK(!room.desktop.waiting());
    room.point(350, 220);
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() == room.below);
    room.point(350, 300);
    room.wait(100 * millisecond);
    room.point(900, 700);
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() == room.below);
    room.point(350, 300);
    room.wait(100 * millisecond);
    room.point(150, 150);
    room.wait(150 * millisecond);
    CHECK(room.desktop.focused() == room.below && room.desktop.waiting());

    Owner wall;
    const WindowId desktop = room.desktop.open(wall, 9, room.layer(0, 0, 1000, 800), WindowKind::Normal);
    room.desktop.setLevel(desktop, DesktopLevel);
    room.obey(wall, desktop);
    room.point(950, 750);
    CHECK(wall.count("enter") == 1);
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() == room.below);
}

CASE("a window that appears under a resting mouse gets the keys only by the stricter rules")
{
    for (const Focusing rule : {Focusing::FollowsMouse, Focusing::UnderMouse, Focusing::StrictlyUnderMouse}) {
        Pair room;
        room.desktop.setManners({.focusing = rule, .focusAfter = 0});
        room.point(350, 300);
        room.wait(0);
        CHECK(room.desktop.focused() == room.above);
        room.desktop.shortcutWindowCommand(room.above, 2);
        room.desktop.committed(room.owner);
        room.wait(0);
        room.wait(0);
        CHECK(room.desktop.focused() == (rule == Focusing::FollowsMouse ? room.above : room.below));
    }
}

CASE("a window under the mouse is raised after its own while")
{
    Pair room;
    room.desktop.setManners({.focusing = Focusing::FollowsMouse, .focusAfter = 0, .raisesItself = true, .raiseAfter = 500 * millisecond});
    room.point(150, 150);
    room.wait(499 * millisecond);
    CHECK(room.desktop.focused() == room.below && room.front() == room.above);
    room.wait(millisecond);
    CHECK(room.front() == room.below);
    room.point(480, 380);
    room.wait(400 * millisecond);
    room.point(900, 700);
    room.wait(400 * millisecond);
    CHECK(room.front() == room.below && room.desktop.focused() == room.above);
}

CASE("a click takes the keys at once and the rule of the mouse does not take them back")
{
    Pair room;
    room.desktop.setManners({.focusing = Focusing::FollowsMouse, .focusAfter = 300 * millisecond});
    room.point(150, 150);
    room.wait(100 * millisecond);
    room.desktop.activate(room.above);
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() == room.above);
    room.desktop.setManners({.focusing = Focusing::UnderMouse, .focusAfter = 300 * millisecond});
    room.point(900, 700);
    room.point(150, 150);
    room.desktop.setManners({});
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() == room.above);
}

CASE("an open menu keeps the keys from following the mouse")
{
    Pair room;
    room.desktop.setManners({.focusing = Focusing::UnderMouse, .focusAfter = 0});
    room.point(350, 300);
    room.press();
    room.release();
    const WindowId popup = room.desktop.open(room.owner, 5, room.layer(0, 0, 50, 50), WindowKind::Popup);
    CHECK(room.desktop.setPopup(popup, room.above, {{30, 40, 0, 0}, 0, RightEdge | BottomEdge, {}, 0, {50, 50}}, true));
    room.obey(room.owner, popup);
    room.point(150, 150);
    room.wait(1000 * millisecond);
    CHECK(room.desktop.focused() != room.below);
}

CASE("the next window with the keys can be the one under the mouse")
{
    for (const bool under : {false, true}) {
        Pair room;
        const WindowId third = room.window(room.owner, room.layer(0, 0, 100, 100), 3);
        room.desktop.setPlace(third, {800, 100});
        room.desktop.setManners({.nextUnderPointer = under});
        room.point(150, 150);
        room.desktop.setState(third, Minimised, true);
        CHECK(room.desktop.focused() == (under ? room.below : room.above));
    }
}

CASE("where the mouse decides alone new windows and closed ones leave the keys to it")
{
    Pair room;
    room.desktop.setManners({.focusing = Focusing::UnderMouse, .focusAfter = 0});
    const WindowId third = room.window(room.owner, room.layer(0, 0, 100, 100), 3);
    room.desktop.setPlace(third, {800, 100});
    CHECK(room.desktop.focused() == room.above && room.front() == third);
    room.desktop.activate(third);
    CHECK(room.desktop.focused() == third);
    room.desktop.setState(third, Minimised, true);
    CHECK(room.desktop.focused() == 0);
    room.desktop.activate(room.below, true);
    CHECK(room.desktop.focused() == 0 && room.front() == room.below);
}

CASE("a window of another desktop is visited, brought or left there")
{
    for (const Elsewhere rule : {Elsewhere::SwitchThere, Elsewhere::BringHere, Elsewhere::Stay}) {
        Pair room;
        CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
        room.desktop.setWindowDesktops(room.below, {"two"});
        room.desktop.setWindowDesktops(room.above, {"one"});
        room.desktop.setManners({.elsewhere = rule});
        room.desktop.activate(room.below);
        CHECK(room.watcher.current == (rule == Elsewhere::SwitchThere ? "two" : "one"));
        CHECK(room.desktopsOf(room.below) == (rule == Elsewhere::BringHere ? "two one " : "two "));
        CHECK(room.desktop.focused() == (rule == Elsewhere::Stay ? room.above : room.below));
        room.desktop.switchDesktop("two");
        CHECK(room.desktop.focused() == room.below);
    }
}

CASE("the wheel over a title bar carries the window from desktop to desktop")
{
    Pair room;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}, {"three", "Three"}}, 1, "one"));
    room.desktop.setWindowDesktops(room.below, {"one"});
    room.desktop.setWindowDesktops(room.above, {"one"});
    room.desktop.setManners({.barWheel = {Act::PreviousDesktop, Act::NextDesktop}});
    room.desktop.setDesktopSlide(300, 45, 20, false);
    room.point(320, 220);
    const auto before = room.desktop.place(room.above);
    room.turn(15);
    CHECK(room.watcher.current == "two" && room.desktopsOf(room.above) == "two " && room.desktop.focused() == room.above);
    const auto shown = [&](LayerId layer) {
        const auto items = room.desktop.scene().frame({{0, 0, 1000, 800}, 1}, room.now).items;
        const auto found = std::ranges::find(items, layer, &Item::layer);
        return found == items.end() ? Rect{-10000, 0, 0, 0} : found->rect;
    };
    CHECK(room.desktop.advanceSlide(room.now));
    room.now += 150 * millisecond;
    CHECK(room.desktop.advanceSlide(room.now));
    CHECK((shown(room.upperBar) == Rect{before->x, before->y - 48, 300, 48}));
    CHECK(shown(room.lowerBar).x < 0);
    room.now += 2000 * millisecond;
    room.desktop.advanceSlide(room.now);
    CHECK(shown(room.lowerBar).x == -10000);
    room.turn(-15);
    room.turn(-15);
    CHECK(room.watcher.current == "three" && room.desktopsOf(room.above) == "three " && room.desktopsOf(room.below) == "one ");
    room.desktop.carry(room.below, "nowhere");
    room.desktop.carry(999, "one");
    CHECK(room.watcher.current == "three");
}

CASE("a window taken along without the keys leaves nobody with them")
{
    Pair room;
    CHECK(room.desktop.configureDesktops({{"one", "One"}, {"two", "Two"}}, 1, "one"));
    room.desktop.setWindowDesktops(room.below, {"one"});
    room.desktop.setWindowDesktops(room.above, {"one"});
    room.desktop.carry(room.below, "two");
    CHECK(room.watcher.current == "two" && room.desktopsOf(room.below) == "two " && room.desktop.focused() == 0);
}

CASE("a minimised window keeps its place in the stack")
{
    Pair room;
    const WindowId third = room.window(room.owner, room.layer(0, 0, 100, 100), 3);
    const auto stack = [&] {
        room.desktop.publish();
        return room.watcher.stack;
    };
    const auto raise = [&](WindowId window) { room.desktop.shortcutWindowCommand(window, 1); };
    const std::vector<WindowId> all{room.below, room.above, third};
    CHECK(stack() == all);
    room.desktop.setState(room.above, Minimised, true);
    CHECK(stack() == all);
    raise(room.below);
    CHECK((stack() == std::vector<WindowId>{room.above, third, room.below}));
    room.desktop.shortcutWindowCommand(third, 2);
    CHECK((stack() == std::vector<WindowId>{third, room.above, room.below}));
    room.desktop.setState(third, Minimised, true);
    room.desktop.setState(room.above, Minimised, false);
    CHECK((stack() == std::vector<WindowId>{third, room.above, room.below}) && room.desktop.focused() == room.below);
    room.desktop.activate(room.above);
    CHECK((stack() == std::vector<WindowId>{third, room.below, room.above}));
    room.point(350, 300);
    room.click();
    CHECK(room.desktop.focused() == room.above);
    room.desktop.closeWindow(third);
    CHECK((stack() == std::vector<WindowId>{room.below, room.above}));
    raise(room.below);
    CHECK((stack() == std::vector<WindowId>{room.above, room.below}));
    const WindowId small = room.desktop.open(room.owner, 4, room.layer(0, 0, 100, 100), WindowKind::Normal);
    room.desktop.setState(small, Minimised, true);
    room.obey(room.owner, small);
    CHECK((stack() == std::vector<WindowId>{room.above, room.below, small}));
}
