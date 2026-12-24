// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "kawase.h"

#include <algorithm>
#include <cmath>

namespace kengine
{
inline constexpr float glassGrid = 32;
inline constexpr float glassMargin = 64;

inline Rect behindGlass(const Item &item, const Kawase &kawase, float scale, float width, float height)
{
    const float margin = std::max(static_cast<float>(kawase.reach()), glassMargin * scale);
    const float grid = glassGrid * scale;
    const float outside = (1 / item.zoom - 1) / 2;
    const float dx = margin + item.rect.width * outside;
    const float dy = margin + item.rect.height * outside;
    const float left = std::round(std::floor((item.rect.x - dx) / grid) * grid);
    const float top = std::round(std::floor((item.rect.y - dy) / grid) * grid);
    const Rect wide{left, top, std::round(std::ceil((item.rect.right() + dx) / grid) * grid) - left, std::round(std::ceil((item.rect.bottom() + dy) / grid) * grid) - top};
    return wide.intersected({0, 0, width, height});
}
}
