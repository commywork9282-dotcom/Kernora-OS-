// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace kengine
{
enum Edge : uint32_t {
    LeftEdge = 1,
    TopEdge = 2,
    RightEdge = 4,
    BottomEdge = 8,
};
inline constexpr uint32_t allEdges = 15;
inline constexpr uint32_t joined = 16;
inline constexpr uint32_t grounded = 32;

inline float nearest(float value)
{
    return std::round(value + std::copysign(1e-5f + std::abs(value) * 1e-6f, value));
}

struct Point {
    float x = 0;
    float y = 0;
    bool operator==(const Point &) const = default;
};

struct Size {
    float width = 0;
    float height = 0;

    bool operator==(const Size &) const = default;
};

struct Rect {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;

    bool empty() const
    {
        return width <= 0 || height <= 0;
    }

    float right() const
    {
        return x + width;
    }

    float bottom() const
    {
        return y + height;
    }

    bool contains(Point point) const
    {
        return point.x >= x && point.y >= y && point.x < right() && point.y < bottom();
    }

    Point confined(Point point) const
    {
        return {std::clamp(point.x, x, std::max(x, right() - 1)), std::clamp(point.y, y, std::max(y, bottom() - 1))};
    }

    Rect intersected(const Rect &other) const
    {
        const float left = std::max(x, other.x);
        const float top = std::max(y, other.y);
        return {left, top, std::max(0.0f, std::min(right(), other.right()) - left), std::max(0.0f, std::min(bottom(), other.bottom()) - top)};
    }

    Rect united(const Rect &other) const
    {
        if (empty()) {
            return other;
        }
        if (other.empty()) {
            return *this;
        }
        const float left = std::min(x, other.x);
        const float top = std::min(y, other.y);
        return {left, top, std::max(right(), other.right()) - left, std::max(bottom(), other.bottom()) - top};
    }

    bool operator==(const Rect &) const = default;
};

struct Borders {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;
    bool operator==(const Borders &) const = default;
};

using Corners = std::array<float, 4>;

struct Color {
    float red = 0;
    float green = 0;
    float blue = 0;
    float alpha = 0;

    bool operator==(const Color &) const = default;
};
}
