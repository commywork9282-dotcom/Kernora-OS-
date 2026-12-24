// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../region.h"
#include "../scene.h"

#include <vector>

namespace kengine
{
struct Shares {
    std::vector<Region> items;
    Region ground;
};

Region solidPart(const Frame &frame, const Item &item);
Shares sharesOf(const Frame &frame, const Region &region, int width, int height);
}
