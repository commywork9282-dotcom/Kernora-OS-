// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motion.h"

#include <array>
#include <cstdint>
#include <optional>

namespace kengine
{
using Gains = std::array<float, 3>;

constexpr int neutralKelvin = 6500;

Gains warmGains(float kelvin);

struct Tint {
    std::array<float, 9> mix;
    std::array<float, 3> most;
};
Tint tintOf(const Gains &gains);

enum class Backlight {
    None,
    Jumps,
    Glides,
};

class Light
{
public:
    void set(float brightness, bool soft);
    void dim(float factor);
    void setBacklight(Backlight backlight);
    bool advance(uint32_t refresh);
    float level() const;
    float gain() const;
    Backlight backlight() const;

private:
    float wanted() const;

    float m_brightness = 1;
    float m_dim = 1;
    bool m_soft = true;
    Backlight m_backlight = Backlight::None;
    std::optional<float> m_level;
};

class Warmth
{
public:
    void set(float kelvin, Nanoseconds duration, Nanoseconds now);
    float at(Nanoseconds time) const;
    bool moving(Nanoseconds time) const;

private:
    float m_from = neutralKelvin;
    float m_to = neutralKelvin;
    Nanoseconds m_begin = 0;
    Nanoseconds m_end = 0;
};
}
