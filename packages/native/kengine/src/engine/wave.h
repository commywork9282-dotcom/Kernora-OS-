// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "geometry.h"

namespace kengine
{
struct Wave {
    Color color;
    float time = 0;
    float size = 0;
    float radial = 0;
    float across = 0;
    float sparkle = 0;
    float ring = 0;
    float fill = 0;
    float blur = 0;
};
}
