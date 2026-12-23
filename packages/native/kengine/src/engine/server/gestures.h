// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"
#include "../motion.h"

#include <cstdint>

namespace kengine
{
enum class GestureKind : uint32_t {
    Swipe = 1,
    Pinch,
    Hold,
};

enum class GesturePhase : uint32_t {
    Begin = 1,
    Update,
    End,
    Cancel,
};

enum class GestureDirection : uint32_t {
    None,
    Left,
    Right,
    Up,
    Down,
};

struct Gesture {
    Nanoseconds time = 0;
    GestureKind kind = GestureKind::Swipe;
    GesturePhase phase = GesturePhase::Begin;
    uint32_t fingers = 0;
    Point delta{};
    float scale = 1;
    float angle = 0;
};
}
