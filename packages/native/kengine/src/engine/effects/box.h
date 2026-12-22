// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"

namespace kengine::effects
{
class Spot
{
public:
    constexpr Spot() = default;
    constexpr Spot(double x, double y)
        : m_x(x)
        , m_y(y)
    {
    }

    constexpr double x() const
    {
        return m_x;
    }
    constexpr double y() const
    {
        return m_y;
    }
    constexpr Spot operator+(Spot other) const
    {
        return {m_x + other.m_x, m_y + other.m_y};
    }
    constexpr Spot operator-(Spot other) const
    {
        return {m_x - other.m_x, m_y - other.m_y};
    }
    constexpr Spot operator*(double factor) const
    {
        return {m_x * factor, m_y * factor};
    }
    Point point() const
    {
        return {static_cast<float>(m_x), static_cast<float>(m_y)};
    }

private:
    double m_x = 0;
    double m_y = 0;
};

class Extent
{
public:
    constexpr Extent() = default;
    constexpr Extent(double width, double height)
        : m_width(width)
        , m_height(height)
    {
    }

    constexpr double width() const
    {
        return m_width;
    }
    constexpr double height() const
    {
        return m_height;
    }
    constexpr bool isEmpty() const
    {
        return m_width <= 0 || m_height <= 0;
    }
    constexpr Extent operator*(double factor) const
    {
        return {m_width * factor, m_height * factor};
    }
    constexpr Extent operator/(double factor) const
    {
        return {m_width / factor, m_height / factor};
    }

private:
    double m_width = 0;
    double m_height = 0;
};

class Box
{
public:
    constexpr Box() = default;
    constexpr Box(double x, double y, double width, double height)
        : m_at(x, y)
        , m_size(width, height)
    {
    }
    constexpr Box(Spot at, Extent size)
        : m_at(at)
        , m_size(size)
    {
    }
    explicit Box(const Rect &rect)
        : m_at(rect.x, rect.y)
        , m_size(rect.width, rect.height)
    {
    }

    constexpr double x() const
    {
        return m_at.x();
    }
    constexpr double y() const
    {
        return m_at.y();
    }
    constexpr double width() const
    {
        return m_size.width();
    }
    constexpr double height() const
    {
        return m_size.height();
    }
    constexpr double left() const
    {
        return x();
    }
    constexpr double top() const
    {
        return y();
    }
    constexpr double right() const
    {
        return x() + width();
    }
    constexpr double bottom() const
    {
        return y() + height();
    }
    constexpr Spot topLeft() const
    {
        return m_at;
    }
    constexpr Spot center() const
    {
        return {x() + width() / 2, y() + height() / 2};
    }
    constexpr Extent size() const
    {
        return m_size;
    }
    constexpr bool isEmpty() const
    {
        return m_size.isEmpty();
    }
    Rect rect() const
    {
        return {static_cast<float>(x()), static_cast<float>(y()), static_cast<float>(width()), static_cast<float>(height())};
    }

private:
    Spot m_at;
    Extent m_size;
};

constexpr Box centred(Spot centre, double side)
{
    return {centre.x() - side / 2, centre.y() - side / 2, side, side};
}
}
