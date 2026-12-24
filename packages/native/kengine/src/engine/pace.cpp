// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pace.h"

#include <algorithm>

namespace kengine
{
namespace
{
constexpr size_t proof = 5;
constexpr int rest = 100;
constexpr Nanoseconds slack = 1000000;
}

void Pace::took(Nanoseconds cost)
{
    m_costs[m_next] = std::max<Nanoseconds>(cost, 0);
    m_next = (m_next + 1) % m_costs.size();
    m_known = std::min(m_known + 1, m_costs.size());
}

Nanoseconds Pace::expected() const
{
    return *std::ranges::max_element(m_costs);
}

Nanoseconds Pace::begin(Nanoseconds now, Nanoseconds shown, Nanoseconds interval, Nanoseconds handover) const
{
    if (m_known < proof || !shown || interval <= 0 || now < shown || now - shown > interval * rest) {
        return now;
    }
    const Nanoseconds next = shown + ((now - shown) / interval + 1) * interval;
    return std::max(now, next - handover - slack - expected());
}
}
