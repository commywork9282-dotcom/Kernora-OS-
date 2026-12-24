// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "manners.h"

#include "../settings.h"

#include <algorithm>
#include <linux/input-event-codes.h>
#include <string>
#include <utility>

namespace kengine
{
namespace
{
constexpr double longestDelay = 60'000;
constexpr double longestCrossing = 10000;

constexpr std::array<std::pair<std::string_view, Act>, 21> acts{{
    {"raise", Act::Raise},
    {"lower", Act::Lower},
    {"operations menu", Act::Menu},
    {"toggle raise and lower", Act::RaiseOrLower},
    {"activate and raise", Act::ActivateRaise},
    {"activate and lower", Act::ActivateLower},
    {"activate", Act::Activate},
    {"activate, pass click and raise on release", Act::ActivatePassRaiseLater},
    {"activate, raise and pass click", Act::ActivateRaisePass},
    {"activate and pass click", Act::ActivatePass},
    {"activate and scroll", Act::ActivatePass},
    {"activate, raise and scroll", Act::ActivateRaisePass},
    {"activate, raise and move", Act::ActivateRaiseMove},
    {"move", Act::Move},
    {"resize", Act::Resize},
    {"minimize", Act::Minimise},
    {"close", Act::Close},
    {"increase opacity", Act::MoreOpaque},
    {"decrease opacity", Act::LessOpaque},
    {"scroll", Act::Nothing},
    {"nothing", Act::Nothing},
}};

constexpr std::array<std::pair<std::string_view, Turning>, 5> turnings{{
    {"raise/lower", {Act::Raise, Act::Lower}},
    {"maximize/restore", {Act::Maximise, Act::Restore}},
    {"above/below", {Act::Above, Act::Below}},
    {"previous/next desktop", {Act::PreviousDesktop, Act::NextDesktop}},
    {"change opacity", {Act::MoreOpaque, Act::LessOpaque}},
}};

constexpr std::array<std::string_view, 4> focusings{"ClickToFocus", "FocusFollowsMouse", "FocusUnderMouse", "FocusStrictlyUnderMouse"};
constexpr std::array<std::string_view, 3> elsewheres{"SwitchToOtherDesktop", "BringToCurrentDesktop", "DoNothing"};

std::string lowered(std::string text)
{
    std::ranges::transform(text, text.begin(), [](char letter) { return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter; });
    return text;
}

template<typename T, size_t N>
T named(const std::array<std::pair<std::string_view, T>, N> &names, const std::optional<std::string> &text, T otherwise)
{
    if (!text) {
        return otherwise;
    }
    const std::string wanted = lowered(*text);
    const auto known = std::ranges::find(names, wanted, [](const auto &entry) { return entry.first; });
    return known == names.end() ? T{} : known->second;
}

template<typename T, size_t N>
T choice(const std::array<std::string_view, N> &names, const Settings &settings, const char *key, T otherwise)
{
    const std::string text = settings.text("Windows", key, "");
    for (size_t each = 0; each < N; ++each) {
        if (text == names[each] || text == std::to_string(each)) {
            return static_cast<T>(each);
        }
    }
    return otherwise;
}
}

Manners Manners::read(const Settings &kwinrc)
{
    Manners manners;
    const auto delay = [&](const char *key, Nanoseconds otherwise) {
        const double value = kwinrc.number("Windows", key, static_cast<double>(otherwise) / 1e6);
        return value >= 0 && value <= longestDelay ? static_cast<Nanoseconds>(value * 1e6) : otherwise;
    };
    const auto buttons = [&](const char *key, Buttons &chosen) {
        for (size_t each = 0; each < chosen.size(); ++each) {
            chosen[each] = named(acts, kwinrc.text("MouseBindings", key + std::to_string(each + 1)), chosen[each]);
        }
    };
    const auto turning = [&](const char *key) {
        return named(turnings, kwinrc.text("MouseBindings", key), Turning{});
    };
    manners.focusing = choice(focusings, kwinrc, "FocusPolicy", manners.focusing);
    manners.focusAfter = delay("DelayFocusInterval", manners.focusAfter);
    manners.nextUnderPointer = kwinrc.flag("Windows", "NextFocusPrefersMouse", manners.nextUnderPointer);
    manners.raisesItself = manners.focusing != Focusing::Click && kwinrc.flag("Windows", "AutoRaise", manners.raisesItself);
    manners.raiseAfter = delay("AutoRaiseInterval", manners.raiseAfter);
    manners.clickRaises = manners.raisesItself || kwinrc.flag("Windows", "ClickRaise", manners.clickRaises);
    manners.elsewhere = choice(elsewheres, kwinrc, "ActivationDesktopPolicy", manners.elsewhere);
    manners.screensApart = kwinrc.flag("Windows", "SeparateScreenFocus", manners.screensApart);
    const double crossing = kwinrc.number("EdgeBarrier", "EdgeBarrier", manners.crossing);
    manners.crossing = crossing >= 0 && crossing <= longestCrossing ? static_cast<float>(crossing) : manners.crossing;
    manners.cornersHold = kwinrc.flag("EdgeBarrier", "CornerBarrier", manners.cornersHold);
    manners.bareWhenLarge = kwinrc.flag("Windows", "BorderlessMaximizedWindows", manners.bareWhenLarge);
    manners.movable = kwinrc.flag("Windows", "InteractiveWindowMoveEnabled", manners.movable);
    manners.guard = static_cast<uint32_t>(std::clamp(kwinrc.number("Windows", "FocusStealingPreventionLevel", manners.guard), 0.0, double{strongestGuard}));
    buttons("CommandWindow", manners.inside);
    manners.insideWheel = named(acts, kwinrc.text("MouseBindings", "CommandWindowWheel"), manners.insideWheel);
    manners.heldByAlt = kwinrc.text("MouseBindings", "CommandAllKey", "Meta") != "Meta";
    buttons("CommandAll", manners.held);
    manners.heldWheel = turning("CommandAllWheel");
    buttons("CommandActiveTitlebar", manners.activeBar);
    buttons("CommandInactiveTitlebar", manners.inactiveBar);
    manners.barWheel = turning("CommandTitlebarWheel");
    return manners;
}

std::optional<size_t> Manners::slotOf(uint32_t button)
{
    switch (button) {
    case BTN_LEFT:
        return 0;
    case BTN_MIDDLE:
        return 1;
    case BTN_RIGHT:
        return 2;
    default:
        return std::nullopt;
    }
}
}
