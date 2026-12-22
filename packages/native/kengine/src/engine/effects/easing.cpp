// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "easing.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kengine::effects
{

static double cubic(double a, double b, double c, double d, double t)
{
    const double u = 1 - t;
    return u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * d;
}

Curve::Curve(std::initializer_list<Knot> points)
    : m_points(points)
{
}

Curve Curve::bezier(double x1, double y1, double x2, double y2)
{
    return Curve({Knot{0, 0}, Knot{x1, y1}, Knot{x2, y2}, Knot{1, 1}});
}

double Curve::at(double x) const
{
    x = std::clamp(x, 0.0, 1.0);
    const size_t segments = (m_points.size() - 1) / 3;
    for (size_t i = 0; i < segments; ++i) {
        const Knot &p0 = m_points[i * 3];
        const Knot &p1 = m_points[i * 3 + 1];
        const Knot &p2 = m_points[i * 3 + 2];
        const Knot &p3 = m_points[i * 3 + 3];
        if (x > p3.x && i + 1 < segments) {
            continue;
        }
        double low = 0;
        double high = 1;
        for (int step = 0; step < 48; ++step) {
            const double mid = (low + high) / 2;
            if (cubic(p0.x, p1.x, p2.x, p3.x, mid) < x) {
                low = mid;
            } else {
                high = mid;
            }
        }
        return cubic(p0.y, p1.y, p2.y, p3.y, (low + high) / 2);
    }
    return 1;
}

namespace Curves
{

const Curve &emphasized()
{
    static const Curve curve({Knot{0, 0}, Knot{0.05, 0}, Knot{0.133333, 0.06}, Knot{0.166666, 0.4},
                              Knot{0.208333, 0.82}, Knot{0.25, 1}, Knot{1, 1}});
    return curve;
}

const Curve &appOpenX()
{
    static const Curve curve({Knot{0, 0}, Knot{0.1217, 0.0462}, Knot{0.15, 0.4686}, Knot{0.1667, 0.66},
                              Knot{0.1834, 0.8878}, Knot{0.1667, 1}, Knot{1, 1}});
    return curve;
}

const Curve &standardDecelerate()
{
    static const Curve curve = Curve::bezier(0, 0, 0, 1);
    return curve;
}

const Curve &standardAccelerate()
{
    static const Curve curve = Curve::bezier(0.3, 0, 1, 1);
    return curve;
}

const Curve &splashIcon()
{
    static const Curve curve = Curve::bezier(0.15, 0, 1, 1);
    return curve;
}

const Curve &splashMask()
{
    static const Curve curve = Curve::bezier(0, 0, 0.4, 1);
    return curve;
}

const Curve &alphaOut()
{
    static const Curve curve = Curve::bezier(0, 0, 0.8, 1);
    return curve;
}

const Curve &touchResponse()
{
    static const Curve curve = Curve::bezier(0.3, 0, 0.1, 1);
    return curve;
}

const Curve &standard()
{
    static const Curve curve = Curve::bezier(0.2, 0, 0, 1);
    return curve;
}

const Curve &linearOutSlowIn()
{
    static const Curve curve = Curve::bezier(0, 0, 0.2, 1);
    return curve;
}

const Curve &fastOutSlowIn()
{
    static const Curve curve = Curve::bezier(0.4, 0, 0.2, 1);
    return curve;
}

const Curve &fastOutLinearIn()
{
    static const Curve curve = Curve::bezier(0.4, 0, 1, 1);
    return curve;
}

const Curve &fastOutSlowInReverse()
{
    static const Curve curve = Curve::bezier(0.8, 0, 0.6, 1);
    return curve;
}

}

double accelerate(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t;
}

double decelerate(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    const double u = 1 - t;
    return 1 - u * u * u;
}

double accelerateDecelerate(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return std::cos((t + 1) * std::numbers::pi) / 2 + 0.5;
}

double accelerateQuad(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t;
}

double decelerateQuad(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return 1 - (1 - t) * (1 - t);
}

double progress(double elapsed, double delay, double duration)
{
    if (duration <= 0) {
        return elapsed >= delay ? 1 : 0;
    }
    return std::clamp((elapsed - delay) / duration, 0.0, 1.0);
}

double lerp(double from, double to, double t)
{
    return from + (to - from) * t;
}

void Spring::start(double from, double to, double velocity, double stiffness, double damping, double threshold)
{
    m_from = from;
    m_to = to;
    m_velocity = velocity;
    m_stiffness = stiffness;
    m_damping = damping;
    m_threshold = threshold;
}

double Spring::displacement(double t) const
{
    const double x0 = m_from - m_to;
    const double v0 = m_velocity;
    const double w0 = std::sqrt(m_stiffness);
    const double z = m_damping;
    if (z < 1) {
        const double a = z * w0;
        const double wd = w0 * std::sqrt(1 - z * z);
        const double b = (v0 + a * x0) / wd;
        return std::exp(-a * t) * (x0 * std::cos(wd * t) + b * std::sin(wd * t));
    }
    if (z == 1) {
        return (x0 + (v0 + w0 * x0) * t) * std::exp(-w0 * t);
    }
    const double root = std::sqrt(z * z - 1);
    const double r1 = -w0 * (z - root);
    const double r2 = -w0 * (z + root);
    const double c2 = (r1 * x0 - v0) / (r1 - r2);
    const double c1 = x0 - c2;
    return c1 * std::exp(r1 * t) + c2 * std::exp(r2 * t);
}

double Spring::value(double t) const
{
    return m_to + displacement(t);
}

double Spring::velocity(double t) const
{
    const double x0 = m_from - m_to;
    const double v0 = m_velocity;
    const double w0 = std::sqrt(m_stiffness);
    const double z = m_damping;
    if (z < 1) {
        const double a = z * w0;
        const double wd = w0 * std::sqrt(1 - z * z);
        const double b = (v0 + a * x0) / wd;
        return std::exp(-a * t) * ((b * wd - a * x0) * std::cos(wd * t) - (x0 * wd + a * b) * std::sin(wd * t));
    }
    if (z == 1) {
        const double c = v0 + w0 * x0;
        return (c - w0 * (x0 + c * t)) * std::exp(-w0 * t);
    }
    const double root = std::sqrt(z * z - 1);
    const double r1 = -w0 * (z - root);
    const double r2 = -w0 * (z + root);
    const double c2 = (r1 * x0 - v0) / (r1 - r2);
    const double c1 = x0 - c2;
    return c1 * r1 * std::exp(r1 * t) + c2 * r2 * std::exp(r2 * t);
}

bool Spring::settled(double t) const
{
    const double valueThreshold = m_threshold * 0.75;
    const double velocityThreshold = valueThreshold * 62.5;
    return std::abs(displacement(t)) < valueThreshold && std::abs(velocity(t)) < velocityThreshold;
}

}
