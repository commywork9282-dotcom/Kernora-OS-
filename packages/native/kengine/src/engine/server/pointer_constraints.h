// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace kengine
{
class WindowOwner;

struct PointerArea {
    LayerId layer;
    uint32_t number;
    std::vector<Rect> region;
    std::optional<Point> hint;

    bool contains(Point point) const;
};

struct PointerConstraint {
    WindowOwner *owner;
    PointerArea area;
    bool lock;
    bool persistent;
};
}
