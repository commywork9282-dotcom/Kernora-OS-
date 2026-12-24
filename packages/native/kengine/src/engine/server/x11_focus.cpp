// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"
#include "window.h"

#include <algorithm>
#include <utility>

namespace kengine
{
namespace
{
constexpr uint32_t longAgo = 1'000'000;
constexpr int usualHold = 2;
constexpr int strongHold = 3;
constexpr int openGuard = 1;
constexpr int strictGuard = 3;
constexpr int closedGuard = strongestGuard;

bool later(uint32_t time, uint32_t than)
{
    return static_cast<int32_t>(time - than) > 0;
}

bool alongside(WindowType type)
{
    return type == WindowType::Splash || type == WindowType::Toolbar || type == WindowType::Utility || type == WindowType::Menu;
}

bool tabbed(WindowType type)
{
    return type == WindowType::Normal || type == WindowType::Dialog || type == WindowType::AppletPopup;
}
}

int Desktop::guardOf(const Window &window) const
{
    return window.rulings.of(&Rule::guard).value_or(static_cast<int>(m_manners.guard));
}

void Desktop::touchUserTime(Window &window, uint32_t time)
{
    if (window.userTime && time != noUserTime && (!window.userTime->used || window.userTime->used == noUserTime || later(time, window.userTime->used))) {
        window.userTime->used = time;
    }
}

void Desktop::setUserTime(WindowId id, const UserTime &time)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal) {
        return;
    }
    if (window->listed && window->userTime) {
        touchUserTime(*window, time.used ? time.used : activationTimestamp());
    } else {
        window->userTime = time;
    }
}

uint32_t Desktop::openingTime(const Window &window) const
{
    if (window.userTime->used != noUserTime) {
        return window.userTime->used;
    }
    const Window *active = find(baseOf(m_focused));
    if (guardOf(window) && active && active->userTime && !sameApplication(*active, window)) {
        const bool known = std::ranges::any_of(m_windows, [&](const auto &entry) {
            const Window &other = *entry.second;
            return other.id != window.id && other.listed && other.userTime && !alongside(other.type) && sameApplication(other, window);
        });
        if (known || find(window.parent)) {
            return 0;
        }
    }
    return window.userTime->created;
}

bool Desktop::mayTakeKeys(const Window &window, uint32_t time) const
{
    if (!time && !window.rulings.of(&Rule::takesKeys).value_or(false)) {
        return false;
    }
    const Window *active = find(baseOf(m_focused));
    const int guard = guardOf(window);
    const int hold = active ? active->rulings.of(&Rule::hold).value_or(usualHold) : 0;
    if (!guard || !hold) {
        return true;
    }
    if (guard == closedGuard || hold == closedGuard) {
        return false;
    }
    if (active->level == DesktopLevel || (hold < strongHold && sameApplication(window, *active))) {
        return true;
    }
    if (guard >= strictGuard && hold >= usualHold) {
        return false;
    }
    if (time == noUserTime) {
        return guard <= openGuard && hold < strongHold;
    }
    return !active->userTime || !later(active->userTime->used, time);
}

bool Desktop::mayRise(const Window &window) const
{
    const Window *active = find(baseOf(m_focused));
    const int guard = guardOf(window);
    if (!guard || guard == closedGuard) {
        return !guard;
    }
    if (!active || active->level == DesktopLevel || sameApplication(window, *active)) {
        return true;
    }
    return guard < strictGuard && (!active->userTime || !window.userTime || !later(active->userTime->used, window.userTime->used));
}

void Desktop::welcomeX11(Window &window)
{
    const uint32_t time = openingTime(window);
    const bool allowed = std::exchange(window.invited, false) || mayTakeKeys(window, time);
    window.userTime->used = time && time != noUserTime ? time : activationTimestamp() - longAgo;
    const WindowId id = window.id;
    if (allowed && !onCurrentDesktop(window)) {
        switchDesktop(desktopsOf(window).back());
    }
    if (allowed && onCurrentDesktop(window)) {
        if (tabbed(window.type) && takesKeys(window, Keys::OnClick) && (m_manners.reasonable() || locked())) {
            focus(id);
        }
        return;
    }
    if (onCurrentDesktop(window)) {
        putUnderActive(window);
    }
    if (!special(window.type)) {
        activate(id, false);
    }
}

void Desktop::requestX11Activation(WindowId id, uint32_t timestamp, bool tool)
{
    const Window *window = find(id);
    if (!window || !window->listed || (!tool && id == baseOf(m_focused))) {
        return;
    }
    const uint32_t time = timestamp || !window->userTime ? timestamp : window->userTime->used;
    if (!tool && !mayTakeKeys(*window, time)) {
        activate(id, false);
    } else if (takesKeys(*window, Keys::OnClick)) {
        tool ? activate(id) : activate(id, true);
    }
}
}
