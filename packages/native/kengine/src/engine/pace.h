// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motion.h"

#include <array>
#include <cstddef>

namespace kengine
{
class Pace
{
public:
    void took(Nanoseconds cost);
    Nanoseconds expected() const;
    Nanoseconds begin(Nanoseconds now, Nanoseconds shown, Nanoseconds interval, Nanoseconds handover) const;

private:
    std::array<Nanoseconds, 30> m_costs{};
    size_t m_next = 0;
    size_t m_known = 0;
};
}
