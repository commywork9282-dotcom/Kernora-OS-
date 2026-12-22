// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "geometry.h"

#include <memory>

namespace kengine
{
struct Pose {
    Size frame;
    Point origin;
    float scale = 1;
    Rect crop;
    float radius = 0;
    float shadow = 1;
    float windowAlpha = 1;
    float opacity = 1;
    float layerAlpha = 0;
    bool layerOver = false;
    Color fill;
    std::shared_ptr<Buffer> icon;
    Rect iconBox;
    float iconAlpha = 1;
    Point revealCenter;
    float revealRadius = 0;
    float revealAlpha = 0;
    float shift = 0;
    bool glass = false;
    bool solid = false;
};
}
