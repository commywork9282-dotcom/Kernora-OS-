// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ripple.h"

#include "easing.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kengine::effects
{
namespace
{
constexpr double distortion = 75;
constexpr double firstBlur = 1.25;
constexpr double lastBlur = 0.5;
constexpr float strength = 115.0f / 255;

struct Fade {
    double inStart;
    double inEnd;
    double outStart;
    double outEnd;
};

constexpr Fade sparkleFade{0, 0.1, 0.4, 1};
constexpr Fade ringFade{0, 0.1, 0.3, 1};
constexpr Fade fillFade{0, 0, 0, 0.6};

double part(double start, double end, double at)
{
    if (start == end) {
        return at > start ? 1 : 0;
    }
    return (std::clamp(at, start, end) - start) / (end - start);
}

float faded(const Fade &fade, double at)
{
    return static_cast<float>(std::min(part(fade.inStart, fade.inEnd, at), 1 - part(fade.outStart, fade.outEnd, at)));
}
}

Wave waveAt(double elapsed, const Color &color)
{
    const double t = std::clamp(elapsed / rippleDuration, 0.0, 1.0);
    const double raw = std::cos((t + 1) * std::numbers::pi) / 2 + 0.5;
    const double grown = Curves::standard().at(raw);
    Wave wave;
    wave.color = color;
    wave.color.alpha = strength;
    wave.time = static_cast<float>(elapsed);
    wave.size = static_cast<float>(grown);
    wave.radial = static_cast<float>(distortion * raw * (1 - raw));
    wave.across = static_cast<float>(distortion * (1 - raw));
    wave.sparkle = faded(sparkleFade, raw);
    wave.ring = faded(ringFade, raw);
    wave.fill = faded(fillFade, raw);
    wave.blur = static_cast<float>(firstBlur + (lastBlur - firstBlur) * grown);
    return wave;
}
}
