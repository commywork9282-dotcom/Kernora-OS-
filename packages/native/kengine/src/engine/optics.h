// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "geometry.h"

#include <array>
#include <cstdint>
#include <optional>

namespace kengine
{
struct Tone {
    std::optional<std::array<float, 9>> filter;
    bool negative = false;

    bool plain() const
    {
        return !filter && !negative;
    }
    bool operator==(const Tone &) const = default;
};

enum class LensPointer : uint32_t {
    Grown,
    Kept,
    Hidden,
};

struct Lens {
    float zoom = 1;
    Point shift;
    bool grid = false;
    LensPointer pointer = LensPointer::Grown;

    bool plain() const
    {
        return zoom == 1 && shift.x == 0 && shift.y == 0;
    }
};
}
