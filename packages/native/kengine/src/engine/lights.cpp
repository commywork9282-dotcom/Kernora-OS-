// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "lights.h"

#include <algorithm>
#include <cmath>

namespace kengine
{
namespace
{
constexpr double gamma = 2.2;
constexpr float darkestNits = 5;
constexpr float brightestNits = 200;
constexpr double changePerSecond = 3;
constexpr double coldestExact = 5000;
constexpr double least = 1000;
constexpr double dimmest = 0.0152;

using Matrix = std::array<double, 9>;

Matrix times(const Matrix &left, const Matrix &right)
{
    Matrix result{};
    for (size_t at = 0; at < result.size(); ++at) {
        for (size_t i = 0; i < 3; ++i) {
            result[at] += left[at / 3 * 3 + i] * right[i * 3 + at % 3];
        }
    }
    return result;
}

double lobe(double wave, double height, double middle, double below, double above)
{
    const double away = (wave - middle) * (wave < middle ? below : above);
    return height * std::exp(-0.5 * away * away);
}

std::array<double, 3> glow(double kelvin)
{
    constexpr double second = 1.4387769e-2;
    double x = 0;
    double y = 0;
    double z = 0;
    for (int wave = 380; wave <= 780; wave += 5) {
        const double metres = wave * 1e-9;
        const double power = 1 / (std::pow(wave / 560.0, 5) * std::expm1(second / (metres * kelvin)));
        x += power * (lobe(wave, 0.362, 442.0, 0.0624, 0.0374) + lobe(wave, 1.056, 599.8, 0.0264, 0.0323) + lobe(wave, -0.065, 501.1, 0.0490, 0.0382));
        y += power * (lobe(wave, 0.821, 568.8, 0.0213, 0.0247) + lobe(wave, 0.286, 530.9, 0.0613, 0.0322));
        z += power * (lobe(wave, 1.217, 437.0, 0.0845, 0.0278) + lobe(wave, 0.681, 459.0, 0.0385, 0.0725));
    }
    std::array<double, 3> color{3.2406 * x - 1.5372 * y - 0.4986 * z, -0.9689 * x + 1.8758 * y + 0.0415 * z, 0.0557 * x - 0.2040 * y + 1.0570 * z};
    const double most = std::ranges::max(color);
    for (double &channel : color) {
        channel = std::pow(std::max(channel, 0.0) / most, 1 / gamma);
    }
    return color;
}

std::array<double, 3> ember(double kelvin)
{
    constexpr double blueFrom = 1900;
    constexpr double blueFull = 2000;
    constexpr double blueTrue = 2900;
    constexpr double greenTrue = 1800;
    constexpr double greenGood = 2700;
    constexpr double blueMiddle = 4200;
    constexpr double blueReach = 1300;
    std::array<double, 3> color = glow(std::max(kelvin, blueFull));
    const double lack = std::clamp((blueTrue - kelvin) / (blueTrue - blueFull), 0.0, 1.0);
    const double blue = (color[2] - 0.0223 * lack * lack) * std::clamp((kelvin - blueFrom) / (blueFull - blueFrom), 0.0, 1.0);
    if (kelvin < blueFull) {
        color = glow(kelvin);
    }
    if (kelvin < greenTrue) {
        const double over = (kelvin - least) / 1000;
        color[1] += -0.0182 + over * (0.1645 + over * (-0.3132 + over * 0.1667));
    } else {
        const double much = std::clamp((greenGood - kelvin) / (greenGood - blueFrom), 0.0, 1.0);
        color[1] -= 0.0063 * much * much * std::min((kelvin - greenTrue) / (blueFrom - greenTrue), 1.0);
    }
    const double away = (kelvin - blueMiddle) / blueReach;
    color[2] = blue + 0.0048 * std::max(0.0, 1 - away * away);
    return color;
}
}

Gains warmGains(float kelvin)
{
    if (kelvin >= neutralKelvin || !std::isfinite(kelvin)) {
        return {1, 1, 1};
    }
    static const std::array<double, 3> neutral = glow(neutralKelvin);
    const double warm = std::max<double>(kelvin, least);
    const std::array<double, 3> color = ember(warm);
    const double toNeutral = std::max(0.0, (warm - coldestExact) / (neutralKelvin - coldestExact));
    Gains gains{};
    for (size_t i = 0; i < gains.size(); ++i) {
        gains[i] = static_cast<float>(std::clamp(color[i] + (1 - neutral[i]) * toNeutral, dimmest, 1.0));
    }
    return gains;
}

Tint tintOf(const Gains &gains)
{
    static const Matrix cones = times({0.8951, 0.2664, -0.1614, -0.7502, 1.7135, 0.0367, 0.0389, -0.0685, 1.0296},
                                      {0.4124564, 0.3575761, 0.1804375, 0.2126729, 0.7151522, 0.0721750, 0.0193339, 0.1191920, 0.9503041});
    static const Matrix colours = times({3.2404542, -1.5371385, -0.4985314, -0.9692660, 1.8760108, 0.0415560, 0.0556434, -0.2040259, 1.0572252},
                                        {0.9869929, -0.1470543, 0.1599627, 0.4323053, 0.5183603, 0.0492912, -0.0085287, 0.0400428, 0.9684867});
    Tint tint{};
    for (size_t i = 0; i < gains.size(); ++i) {
        tint.most[i] = static_cast<float>(std::pow(static_cast<double>(gains[i]), gamma));
    }
    Matrix light{};
    for (size_t row = 0; row < gains.size(); ++row) {
        const double *cone = &cones[row * 3];
        const double seen = (cone[0] * tint.most[0] + cone[1] * tint.most[1] + cone[2] * tint.most[2]) / (cone[0] + cone[1] + cone[2]);
        for (size_t column = 0; column < gains.size(); ++column) {
            light[row * 3 + column] = seen * cone[column];
        }
    }
    std::ranges::transform(times(colours, light), tint.mix.begin(), [](double value) { return static_cast<float>(value); });
    return tint;
}

void Light::set(float brightness, bool soft)
{
    m_brightness = std::clamp(brightness, 0.0f, 1.0f);
    m_soft = soft;
}

void Light::dim(float factor)
{
    m_dim = std::clamp(factor, 0.0f, 1.0f);
}

void Light::setBacklight(Backlight backlight)
{
    if (m_backlight != backlight) {
        m_backlight = backlight;
        m_level.reset();
    }
}

float Light::wanted() const
{
    return m_brightness * m_dim;
}

bool Light::advance(uint32_t refresh)
{
    const float target = wanted();
    if (!m_level || m_backlight == Backlight::Jumps) {
        m_level = target;
        return false;
    }
    const double most = changePerSecond * 1000 / std::max(refresh, 1000u);
    const double now = std::pow(*m_level, 1 / gamma);
    const double next = std::pow(target, 1 / gamma);
    if (std::abs(next - now) <= most) {
        m_level = target;
        return false;
    }
    m_level = static_cast<float>(std::pow(now + std::copysign(most, next - now), gamma));
    return true;
}

float Light::level() const
{
    return m_level.value_or(wanted());
}

float Light::gain() const
{
    if (m_backlight != Backlight::None || !m_soft) {
        return 1;
    }
    return static_cast<float>(std::pow((darkestNits + (brightestNits - darkestNits) * level()) / brightestNits, 1 / gamma));
}

Backlight Light::backlight() const
{
    return m_backlight;
}

void Warmth::set(float kelvin, Nanoseconds duration, Nanoseconds now)
{
    m_from = at(now);
    m_to = kelvin;
    m_begin = now;
    m_end = now + std::max<Nanoseconds>(duration, 0);
}

float Warmth::at(Nanoseconds time) const
{
    if (time >= m_end) {
        return m_to;
    }
    const double done = static_cast<double>(std::max(time - m_begin, Nanoseconds{0})) / static_cast<double>(m_end - m_begin);
    return m_from + (m_to - m_from) * static_cast<float>(done);
}

bool Warmth::moving(Nanoseconds time) const
{
    return time < m_end;
}
}
