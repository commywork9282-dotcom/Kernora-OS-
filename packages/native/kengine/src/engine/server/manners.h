// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../motion.h"

#include <array>
#include <cstdint>
#include <optional>

namespace kengine
{
class Settings;

enum class Act : uint32_t {
    Nothing,
    Raise,
    Lower,
    Menu,
    RaiseOrLower,
    ActivateRaise,
    ActivateLower,
    Activate,
    ActivateRaisePass,
    ActivatePassRaiseLater,
    ActivatePass,
    ActivateRaiseMove,
    Move,
    Resize,
    Minimise,
    Close,
    MoreOpaque,
    LessOpaque,
    Maximise,
    Restore,
    Above,
    Below,
    PreviousDesktop,
    NextDesktop,
};

struct Turning {
    Act up = Act::Nothing;
    Act down = Act::Nothing;
    bool operator==(const Turning &) const = default;
};

enum class Focusing : uint32_t {
    Click,
    FollowsMouse,
    UnderMouse,
    StrictlyUnderMouse,
};

enum class Elsewhere : uint32_t {
    SwitchThere,
    BringHere,
    Stay,
};

inline constexpr uint32_t strongestGuard = 4;

struct Manners {
    using Buttons = std::array<Act, 3>;

    static Manners read(const Settings &kwinrc);
    static std::optional<size_t> slotOf(uint32_t button);
    bool reasonable() const { return focusing <= Focusing::FollowsMouse; }

    Focusing focusing = Focusing::Click;
    Nanoseconds focusAfter = 300'000'000;
    bool nextUnderPointer = false;
    bool clickRaises = true;
    bool raisesItself = false;
    Nanoseconds raiseAfter = 750'000'000;
    Elsewhere elsewhere = Elsewhere::SwitchThere;
    bool screensApart = true;
    float crossing = 100;
    bool cornersHold = true;
    bool bareWhenLarge = false;
    bool movable = true;
    uint32_t guard = 1;
    Buttons inside{Act::ActivatePassRaiseLater, Act::ActivatePass, Act::ActivatePass};
    Act insideWheel = Act::Nothing;
    bool heldByAlt = false;
    Buttons held{Act::Move, Act::RaiseOrLower, Act::Resize};
    Turning heldWheel;
    Buttons activeBar{Act::Raise, Act::Nothing, Act::Menu};
    Buttons inactiveBar{Act::ActivateRaise, Act::Nothing, Act::Menu};
    Turning barWheel;
    bool operator==(const Manners &) const = default;
};
}
