// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "motion.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kengine
{
namespace
{
constexpr double nanosecondsPerSecond = 1e9;
constexpr double settledSpeedFactor = 62.5;
constexpr double longestStep = 0.01;
constexpr double steadyStep = 0.5;
constexpr double longestGlide = 10;

double bezier(double t, double first, double second)
{
    const double u = 1 - t;
    return 3 * u * u * t * first + 3 * u * t * t * second + t * t * t;
}

double bezierSlope(double t, double first, double second)
{
    const double u = 1 - t;
    return 3 * u * u * first + 6 * u * t * (second - first) + 3 * t * t * (1 - second);
}
}

Sample solveSpring(const Spring &spring, double offset, double velocity, double seconds)
{
    const double omega = std::sqrt(spring.stiffness);
    const double zeta = spring.dampingRatio;
    if (seconds <= 0) {
        return {offset, velocity};
    }
    if (std::abs(zeta - 1) < 1e-6) {
        const double b = velocity + omega * offset;
        const double decay = std::exp(-omega * seconds);
        return {(offset + b * seconds) * decay, (b - omega * (offset + b * seconds)) * decay};
    }
    if (zeta < 1) {
        const double damped = omega * std::sqrt(1 - zeta * zeta);
        const double b = (velocity + zeta * omega * offset) / damped;
        const double decay = std::exp(-zeta * omega * seconds);
        const double cosine = std::cos(damped * seconds);
        const double sine = std::sin(damped * seconds);
        const double value = decay * (offset * cosine + b * sine);
        return {value, decay * damped * (b * cosine - offset * sine) - zeta * omega * value};
    }
    const double root = omega * std::sqrt(zeta * zeta - 1);
    const double slow = -zeta * omega + root;
    const double fast = -zeta * omega - root;
    const double b = (velocity - slow * offset) / (fast - slow);
    const double a = offset - b;
    const double first = a * std::exp(slow * seconds);
    const double second = b * std::exp(fast * seconds);
    return {first + second, slow * first + fast * second};
}

double solveCurve(const Curve &curve, double progress)
{
    if (progress <= 0) {
        return 0;
    }
    if (progress >= 1) {
        return 1;
    }
    double low = 0;
    double high = 1;
    double t = progress;
    for (int step = 0; step < 48; ++step) {
        const double miss = bezier(t, curve.x1, curve.x2) - progress;
        if (std::abs(miss) < 1e-9) {
            break;
        }
        (miss > 0 ? high : low) = t;
        const double slope = bezierSlope(t, curve.x1, curve.x2);
        const double guess = slope > 1e-6 ? t - miss / slope : low;
        t = guess > low && guess < high ? guess : (low + high) / 2;
    }
    return bezier(t, curve.y1, curve.y2);
}

Motion::Motion(double value)
    : m_from{value, 0}
    , m_target(value)
{
}

void Motion::jump(double value)
{
    m_kind = std::monostate{};
    m_from = {value, 0};
    m_target = value;
}

void Motion::spring(const Spring &spring, double target, std::optional<double> velocity, Nanoseconds now, Nanoseconds delay)
{
    m_from = at(now);
    if (velocity) {
        m_from.velocity = *velocity;
    }
    m_target = target;
    m_start = now + std::max<Nanoseconds>(delay, 0);
    m_kind = spring;
}

void Motion::curve(const Curve &curve, double target, Nanoseconds now, Nanoseconds delay)
{
    m_from = at(now);
    m_target = target;
    m_start = now + std::max<Nanoseconds>(delay, 0);
    m_kind = curve;
}

Sample Motion::at(Nanoseconds now) const
{
    if (std::holds_alternative<std::monostate>(m_kind)) {
        return {m_target, 0};
    }
    if (now < m_start) {
        return {m_from.value, 0};
    }
    const double seconds = (now - m_start) / nanosecondsPerSecond;
    if (const Spring *spring = std::get_if<Spring>(&m_kind)) {
        const Sample sample = solveSpring(*spring, m_from.value - m_target, m_from.velocity, seconds);
        return {m_target + sample.value, sample.velocity};
    }
    const Curve &curve = std::get<Curve>(m_kind);
    if (now - m_start >= curve.duration) {
        return {m_target, 0};
    }
    const double length = curve.duration / nanosecondsPerSecond;
    const double progress = seconds / length;
    constexpr double step = 1e-4;
    const double before = solveCurve(curve, progress - step);
    const double after = solveCurve(curve, progress + step);
    const double distance = m_target - m_from.value;
    return {m_from.value + distance * solveCurve(curve, progress), distance * (after - before) / (2 * step * length)};
}

bool Motion::settled(Nanoseconds now, double threshold) const
{
    if (std::holds_alternative<std::monostate>(m_kind)) {
        return true;
    }
    if (now < m_start) {
        return false;
    }
    if (const Curve *curve = std::get_if<Curve>(&m_kind)) {
        return now - m_start >= curve->duration;
    }
    const Sample sample = at(now);
    return std::abs(sample.value - m_target) < threshold && std::abs(sample.velocity) < threshold * settledSpeedFactor;
}

bool Motion::moving() const
{
    return !std::holds_alternative<std::monostate>(m_kind);
}

double Motion::target() const
{
    return m_target;
}

void Motion::finish()
{
    jump(m_target);
}

Glide::Glide(const Spring &spring)
{
    set(spring);
}

void Glide::set(const Spring &spring)
{
    m_spring = spring;
    m_step = std::min(longestStep, steadyStep / std::sqrt(spring.stiffness));
}

void Glide::start(double from, double target)
{
    m_after = {from, now().velocity};
    m_share = 1;
    m_target = target;
}

void Glide::advance(Nanoseconds passed)
{
    const double seconds = std::clamp(static_cast<double>(passed) / nanosecondsPerSecond, 0.0, longestGlide);
    for (m_share += seconds / m_step; m_share > 1; m_share -= 1) {
        m_before = std::exchange(m_after, next());
    }
}

Sample Glide::now() const
{
    return {std::lerp(m_before.value, m_after.value, m_share), std::lerp(m_before.velocity, m_after.velocity, m_share)};
}

bool Glide::arrived(double near) const
{
    const Sample sample = now();
    return std::abs(sample.value - m_target) <= near && std::abs(sample.velocity) <= near;
}

Sample Glide::next() const
{
    const double friction = 2 * std::sqrt(m_spring.stiffness) * m_spring.dampingRatio;
    const double away = m_after.value - m_target;
    const double speed = m_after.velocity;
    const auto push = [&](double time, double pushed) {
        return -m_spring.stiffness * (away + speed * time) - friction * (speed + pushed * time);
    };
    const double first = push(0, 0);
    const double second = push(m_step / 2, first);
    const double third = push(m_step / 2, second);
    const double fourth = push(m_step, third);
    return {m_after.value + speed * m_step, speed + (first + 2 * second + 2 * third + fourth) * m_step / 6};
}
}
