// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr uint32_t shiftBit = 1;
constexpr uint32_t controlBit = 1 << 2;
constexpr uint32_t altBit = 1 << 3;
constexpr uint32_t metaBit = 1 << 6;
constexpr float opacityStep = 0.1f;
constexpr float leastOpacity = 0.1f;
constexpr int32_t wholeNotch = 120;
constexpr float notchDistance = 15;

uint32_t nearestEdges(Point point, const Rect &rect)
{
    const auto side = [](float at, float parts, uint32_t low, uint32_t high) {
        return at < 1 / parts ? low : at >= (parts - 1) / parts ? high : 0u;
    };
    const float across = rect.width > 0 ? (point.x - rect.x) / rect.width : 0;
    const float along = rect.height > 0 ? (point.y - rect.y) / rect.height : 0;
    const uint32_t edges = side(across, 3, LeftEdge, RightEdge) | side(along, 3, TopEdge, BottomEdge);
    return edges ? edges : side(across, 2, LeftEdge, RightEdge);
}
}

void Desktop::setManners(const Manners &manners)
{
    const Manners old = std::exchange(m_manners, manners);
    if (old.bareWhenLarge && !m_manners.bareWhenLarge) {
        for (const auto &[id, window] : m_windows) {
            if (window->states & Maximised) {
                setBare(id, false);
            }
        }
    }
    if (old.movable != m_manners.movable) {
        changed();
    }
    if (m_manners.focusing == Focusing::Click) {
        m_focusDue.reset();
        m_raiseDue.reset();
    }
}

Rect Desktop::placeOf(const Window &window) const
{
    const Size size = sizeOf(window);
    return {window.at.x, window.at.y, size.width, size.height};
}

WindowId Desktop::windowAt(Point point) const
{
    const auto top = std::ranges::find_if(m_order.rbegin(), m_order.rend(), [&](WindowId id) {
        const Window *window = find(id);
        return window && window->shown && !window->popup() && !(window->hints & x11Hints) && onCurrentDesktop(*window) && placeOf(*window).contains(point);
    });
    return top == m_order.rend() ? 0 : *top;
}

bool Desktop::covered(const Window &window) const
{
    const Rect place = placeOf(window);
    for (auto id = m_order.rbegin(); id != m_order.rend() && *id != window.id; ++id) {
        const Window *other = find(*id);
        if (!other || other->hints & x11Hints || (other->states & KeptAbove && !(window.states & KeptAbove))
            || (window.states & KeptBelow && !(other->states & KeptBelow))) {
            continue;
        }
        if (other->shown && onCurrentDesktop(*other) && !placeOf(*other).intersected(place).empty()) {
            return true;
        }
    }
    return false;
}

bool Desktop::commanding() const
{
    constexpr uint32_t combining = shiftBit | controlBit | altBit | metaBit;
    const uint32_t held = m_modifiers.depressed | m_modifiers.latched | m_modifiers.locked;
    return (held & combining) == (m_manners.heldByAlt ? altBit : metaBit) && !m_constrainedPointer && !locked() && m_keyHold != KeyHold::Everything;
}

bool Desktop::perform(Act act, WindowId id, Point at, std::optional<int32_t> finger)
{
    Window *window = find(id);
    if (!window || window->hints & x11Hints) {
        return true;
    }
    if (window->popup()) {
        return act == Act::Nothing || act == Act::Move || act == Act::ActivatePass || act == Act::ActivateRaisePass || act == Act::ActivatePassRaiseLater;
    }
    const bool active = id == baseOf(m_focused);
    const bool deaf = !takesKeys(*window, Keys::OnClick);
    switch (act) {
    case Act::Nothing:
        return true;
    case Act::Raise:
        raise(*window);
        return false;
    case Act::Lower:
        lower(*window);
        if (const WindowId next = active && m_manners.reasonable() ? windowAt(m_pointer) : 0) {
            giveKeys(next);
        }
        return false;
    case Act::Menu:
        if (active && m_manners.clickRaises) {
            raise(*window);
        }
        for (DeskWatcher *watcher : m_watchers) {
            watcher->menuWanted(id, at);
        }
        return false;
    case Act::RaiseOrLower:
        askOrder(id, StackOrder::Opposite, 0, StackAsker::Tool);
        return false;
    case Act::ActivateRaise: {
        const bool passes = active || (deaf && !covered(*window));
        touchWindow(id);
        return passes;
    }
    case Act::ActivateLower:
        giveKeys(id);
        lower(*window);
        return deaf;
    case Act::Activate:
        giveKeys(id);
        return active || deaf;
    case Act::ActivateRaisePass:
        touchWindow(id);
        return true;
    case Act::ActivatePassRaiseLater:
    case Act::ActivatePass:
        giveKeys(id);
        return true;
    case Act::ActivateRaiseMove:
        touchWindow(id);
        return pull(*window, false, at, finger);
    case Act::Move:
        return pull(*window, false, at, finger);
    case Act::Resize:
        return pull(*window, true, at, finger);
    case Act::Minimise:
        if (!(infoOf(*window).states & NotMinimisable)) {
            setState(id, Minimised, true);
        }
        return false;
    case Act::Close:
        askToClose(id);
        return false;
    case Act::Maximise:
    case Act::Restore:
        if (!(infoOf(*window).states & NotMaximisable)) {
            setState(id, Maximised, act == Act::Maximise);
        }
        return false;
    case Act::Above:
    case Act::Below: {
        const uint32_t wanted = act == Act::Above ? KeptAbove : KeptBelow;
        if (window->kind == WindowKind::Normal) {
            keep(*window, window->states & anyKeeping & ~wanted ? 0 : wanted);
        }
        return false;
    }
    case Act::MoreOpaque:
    case Act::LessOpaque:
        if (window->level != DesktopLevel) {
            setOpacity(id, std::clamp(window->opacity + (act == Act::MoreOpaque ? opacityStep : -opacityStep), leastOpacity, 1.0f));
        }
        return false;
    case Act::PreviousDesktop:
    case Act::NextDesktop: {
        const auto count = std::ssize(m_desktops);
        const auto here = std::ranges::find(m_desktops, m_currentDesktop, &VirtualDesktopInfo::id) - m_desktops.begin();
        if (count > 0 && here < count) {
            const std::string to = m_desktops[static_cast<size_t>((here + (act == Act::NextDesktop ? 1 : count - 1)) % count)].id;
            carry(id, to);
        }
        return false;
    }
    }
    return true;
}

bool Desktop::pull(Window &window, bool resize, Point at, std::optional<int32_t> finger)
{
    const bool plain = window.kind == WindowKind::Normal && window.level != DesktopLevel;
    const bool resting = window.type == WindowType::Splash || window.type == WindowType::Toolbar;
    if (!finger && m_buttons.empty()) {
        return true;
    }
    if (!resize) {
        if (!plain || (special(window.type) && !resting) || window.type == WindowType::AppletPopup) {
            return true;
        }
        grab(window, 0, at, finger);
    } else if (plain && !special(window.type) && !resting && infoOf(window).states & Resizable) {
        grab(window, nearestEdges(at, placeOf(window)), at, finger);
    }
    return false;
}

Act Desktop::barAct(const Window &window, uint32_t button) const
{
    const std::optional<size_t> slot = Manners::slotOf(button);
    const bool active = window.id == baseOf(m_focused) || !takesKeys(window, Keys::OnClick);
    return !slot ? Act::Nothing : (active ? m_manners.activeBar : m_manners.inactiveBar)[*slot];
}

void Desktop::pressBar(const WindowOwner &framer, WindowId id, uint32_t button, uint32_t number, Point at)
{
    const Window *window = find(id);
    if (!window || m_framer != &framer || !window->shown || locked()) {
        return;
    }
    const Act act = barAct(*window, button);
    if (act == Act::Menu || act == Act::Minimise) {
        m_spentPress = number;
    }
    perform(act, id, at, std::nullopt);
}

void Desktop::pressGrip(const Grip &grip, uint32_t button, Point at, Nanoseconds time, std::optional<int32_t> finger)
{
    const Window *window = find(grip.window);
    if (!window) {
        return;
    }
    const Act act = barAct(*window, button);
    if (button == BTN_LEFT && holdGrip(grip, at, time, finger, act != Act::Menu && act != Act::Minimise)) {
        return;
    }
    perform(act, grip.window, at, finger);
}

bool Desktop::pressWindow(WindowId id, uint32_t button, Point at, std::optional<int32_t> finger)
{
    const Window *window = find(id);
    if (!window || window->popup() || window->hints & x11Hints) {
        return true;
    }
    if (id == baseOf(m_focused)) {
        return !m_manners.clickRaises || perform(Act::ActivateRaisePass, id, at, finger);
    }
    const std::optional<size_t> slot = Manners::slotOf(button);
    return perform(slot ? m_manners.inside[*slot] : Act::ActivatePass, id, at, finger);
}

void Desktop::letWindowGo(WindowId id, uint32_t button)
{
    const std::optional<size_t> slot = Manners::slotOf(button);
    Window *window = find(id);
    if (slot && m_manners.inside[*slot] == Act::ActivatePassRaiseLater && window && !window->popup() && id == baseOf(m_focused)) {
        raise(*window);
    }
}

std::optional<bool> Desktop::pressWithKey(uint32_t button)
{
    const std::optional<size_t> slot = Manners::slotOf(button);
    const WindowId over = m_under ? m_under->window : m_grip ? m_grip->window : 0;
    const Window *window = find(over);
    if (!slot || !window || window->hints & x11Hints || !commanding()) {
        return std::nullopt;
    }
    return perform(m_manners.held[*slot], over, m_pointer, std::nullopt);
}

bool Desktop::turnOver(float value, int32_t steps)
{
    const WindowId over = m_under ? m_under->window : m_grip ? m_grip->window : 0;
    const Window *window = find(over);
    if (!window || window->hints & x11Hints || locked() || value == 0) {
        return false;
    }
    const auto chosen = [](const Turning &turning, float away) { return away < 0 ? turning.up : turning.down; };
    if (commanding()) {
        return !perform(chosen(m_manners.heldWheel, value), over, m_pointer, std::nullopt);
    }
    if (m_under && m_under->bar) {
        m_barTurn.first += value;
        m_barTurn.second += steps;
        if (std::abs(m_barTurn.second) >= wholeNotch || (!steps && std::abs(m_barTurn.first) >= notchDistance)) {
            perform(chosen(m_manners.barWheel, std::exchange(m_barTurn, {}).first), over, m_pointer, std::nullopt);
        }
        return true;
    }
    return m_under && over != baseOf(m_focused) && !perform(m_manners.insideWheel, over, m_pointer, std::nullopt);
}

void Desktop::follow(bool walked)
{
    if (topPopup()) {
        m_focusDue.reset();
        m_raiseDue.reset();
        return;
    }
    const WindowId over = m_under && !m_under->bar ? m_under->window : 0;
    if (std::exchange(m_followed, over) == over) {
        return;
    }
    m_focusDue.reset();
    m_raiseDue.reset();
    const Window *window = find(over);
    if (m_manners.focusing == Focusing::Click || !window || window->popup() || window->hints & x11Hints || window->dock || window->type == WindowType::Dock || window->level == DesktopLevel || locked()) {
        return;
    }
    if (m_manners.raisesItself && walked) {
        m_raiseDue = {over, frameTime() + m_manners.raiseAfter};
    }
    if (m_manners.focusing != Focusing::FollowsMouse || walked) {
        m_focusDue = {over, frameTime() + m_manners.focusAfter};
    }
    changed();
}

void Desktop::followOverdue()
{
    const auto due = [this](std::optional<std::pair<WindowId, Nanoseconds>> &wait) {
        if (!wait || locked()) {
            wait.reset();
            return WindowId{0};
        }
        if (frameTime() < wait->second) {
            m_waiting = true;
            return WindowId{0};
        }
        return std::exchange(wait, std::nullopt)->first;
    };
    if (const WindowId id = due(m_focusDue)) {
        giveKeys(id);
    }
    if (Window *window = find(due(m_raiseDue)); window && window->shown) {
        raise(*window);
    }
}

void Desktop::moveAlong(WindowId id, const std::string &desktop)
{
    Window *window = find(id);
    while (Window *parent = window ? find(window->parent) : nullptr) {
        window = parent;
    }
    if (window && !window->desktops.empty() && !ruledDesktops(*window)) {
        window->desktops = {desktop};
    }
}

void Desktop::carry(WindowId id, std::string_view desktop)
{
    const Window *window = find(id);
    if (!window || locked() || window->kind != WindowKind::Normal || window->level == DesktopLevel || window->type == WindowType::Dock || !hasDesktop(desktop)
        || desktop == m_currentDesktop || (m_grab && m_grab->window != id)) {
        return;
    }
    const bool active = id == baseOf(m_focused);
    const std::string to(desktop);
    moveAlong(id, to);
    m_carried = id;
    switchDesktop(to);
    m_carried = 0;
    active ? giveKeys(id) : focus(0);
}
}
