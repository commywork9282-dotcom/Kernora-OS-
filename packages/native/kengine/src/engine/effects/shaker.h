// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../geometry.h"
#include "../motion.h"

#include <optional>
#include <vector>

namespace kengine::effects
{
inline constexpr float mostGrowth = 4;

struct Shaking {
    Nanoseconds interval = 1000000000;
    float sensitivity = 4;
    float growth = 3;
    float more = 1;
};

class Shaker
{
public:
    void set(std::optional<Shaking> wish, Nanoseconds now);
    bool on() const;
    float largest() const;
    bool moved(Point at, Nanoseconds when, Nanoseconds now);
    void forget();
    bool step(Nanoseconds now);
    float size() const;

private:
    struct Stop {
        Point at;
        Nanoseconds when = 0;
    };

    bool shaken(Point at, Nanoseconds when);
    void aim(float size, Nanoseconds now);

    std::optional<Shaking> m_wish;
    std::vector<Stop> m_path;
    float m_size = 1;
    float m_from = 1;
    float m_to = 1;
    Nanoseconds m_start = 0;
    Nanoseconds m_rest = 0;
};
}
