// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "popup.h"

#include <vector>

namespace kengine
{
struct Margins {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;
};

struct Dock {
    uint32_t output = 0;
    uint32_t edges = 0;
    Size size;
    Margins margins;
    float reserve = 0;
};

Size dockSize(const Dock &dock, const Rect &room);
Point dockPlace(const Dock &dock, const Rect &room, Size size);
Rect roomBeside(const Dock &dock, const Rect &room);
struct Strut {
    Rect place;
    uint32_t edge = 0;
    bool operator==(const Strut &) const = default;
};

Strut strutOf(const Dock &dock, const Rect &room, const Rect &place);
Rect refitted(const Rect &window, const Rect &before, const std::vector<Strut> &strutsBefore, const Rect &now, const std::vector<Strut> &struts);
}
