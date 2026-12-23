// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shaker.h"

#include <algorithm>
#include <cmath>

namespace kengine::effects
{
namespace
{
constexpr Nanoseconds growing = 200000000;
constexpr Nanoseconds staying = 2000000000;
constexpr float slack = 1;
constexpr float leastReach = 100;
constexpr float mostSteps = 8;
constexpr size_t longestPath = 4096;

bool sameWay(float a, float b)
{
    return (a >= -slack && b >= -slack) || (a <= slack && b <= slack);
}

float eased(float part)
{
    const float rest = 2 - 2 * part;
    return part < 0.5f ? 4 * part * part * part : 1 - rest * rest * rest / 2;
}
}

void Shaker::set(std::optional<Shaking> wish, Nanoseconds now)
{
    m_wish = wish;
    m_path.clear();
    if (!m_wish && m_to != 1) {
        aim(1, now);
    }
}

bool Shaker::on() const
{
    return m_wish.has_value();
}

float Shaker::largest() const
{
    return m_wish ? m_wish->growth + mostSteps * m_wish->more : 1;
}

float Shaker::size() const
{
    return m_size;
}

void Shaker::forget()
{
    m_path.clear();
}

bool Shaker::moved(Point at, Nanoseconds when, Nanoseconds now)
{
    if (!m_wish || !shaken(at, when)) {
        return false;
    }
    aim(m_to == 1 ? m_wish->growth : std::min(m_to + m_wish->more, std::max(largest(), m_wish->growth) * mostGrowth), now);
    m_rest = now + staying;
    return true;
}

bool Shaker::shaken(Point at, Nanoseconds when)
{
    const auto fresh = std::ranges::find_if(m_path, [&](const Stop &stop) {
        return when - stop.when < m_wish->interval;
    });
    m_path.erase(m_path.begin(), fresh);
    if (m_path.size() >= 2) {
        Stop &last = m_path.back();
        const Stop &before = m_path[m_path.size() - 2];
        if (sameWay(last.at.x - before.at.x, at.x - last.at.x) && sameWay(last.at.y - before.at.y, at.y - last.at.y)) {
            last = {at, when};
            return false;
        }
    }
    if (m_path.size() == longestPath) {
        m_path.erase(m_path.begin());
    }
    m_path.push_back({at, when});
    Point low = at;
    Point high = at;
    float length = 0;
    for (size_t i = 0; i < m_path.size(); ++i) {
        const Point here = m_path[i].at;
        low = {std::min(low.x, here.x), std::min(low.y, here.y)};
        high = {std::max(high.x, here.x), std::max(high.y, here.y)};
        if (i > 0) {
            length += std::hypot(here.x - m_path[i - 1].at.x, here.y - m_path[i - 1].at.y);
        }
    }
    const float reach = std::hypot(high.x - low.x, high.y - low.y);
    if (reach < leastReach || length <= m_wish->sensitivity * reach) {
        return false;
    }
    m_path.clear();
    return true;
}

void Shaker::aim(float size, Nanoseconds now)
{
    if (size != m_to) {
        m_from = m_size;
        m_to = size;
        m_start = now;
    }
}

bool Shaker::step(Nanoseconds now)
{
    if (m_to != 1 && m_wish && now >= m_rest) {
        aim(1, now);
    }
    if (m_size != m_to) {
        const float part = std::clamp(static_cast<float>(now - m_start) / static_cast<float>(growing), 0.0f, 1.0f);
        m_size = part < 1 ? m_from + (m_to - m_from) * eased(part) : m_to;
    }
    return m_size != 1 || m_to != 1;
}
}
