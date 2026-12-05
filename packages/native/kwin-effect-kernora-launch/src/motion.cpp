// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "motion.h"

#include <algorithm>
#include <cmath>

namespace Kernora
{

static qreal cubic(qreal a, qreal b, qreal c, qreal d, qreal t)
{
    const qreal u = 1 - t;
    return u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * d;
}

Curve::Curve(std::initializer_list<QPointF> points)
    : m_points(points)
{
}

Curve Curve::bezier(qreal x1, qreal y1, qreal x2, qreal y2)
{
    return Curve({QPointF(0, 0), QPointF(x1, y1), QPointF(x2, y2), QPointF(1, 1)});
}

qreal Curve::at(qreal x) const
{
    x = std::clamp(x, 0.0, 1.0);
    const size_t segments = (m_points.size() - 1) / 3;
    for (size_t i = 0; i < segments; ++i) {
        const QPointF &p0 = m_points[i * 3];
        const QPointF &p1 = m_points[i * 3 + 1];
        const QPointF &p2 = m_points[i * 3 + 2];
        const QPointF &p3 = m_points[i * 3 + 3];
        if (x > p3.x() && i + 1 < segments) {
            continue;
        }
        qreal low = 0;
        qreal high = 1;
        for (int step = 0; step < 48; ++step) {
            const qreal mid = (low + high) / 2;
            if (cubic(p0.x(), p1.x(), p2.x(), p3.x(), mid) < x) {
                low = mid;
            } else {
                high = mid;
            }
        }
        return cubic(p0.y(), p1.y(), p2.y(), p3.y(), (low + high) / 2);
    }
    return 1;
}

namespace Curves
{

const Curve &emphasized()
{
    static const Curve curve({QPointF(0, 0), QPointF(0.05, 0), QPointF(0.133333, 0.06), QPointF(0.166666, 0.4),
                              QPointF(0.208333, 0.82), QPointF(0.25, 1), QPointF(1, 1)});
    return curve;
}

const Curve &appOpenX()
{
    static const Curve curve({QPointF(0, 0), QPointF(0.1217, 0.0462), QPointF(0.15, 0.4686), QPointF(0.1667, 0.66),
                              QPointF(0.1834, 0.8878), QPointF(0.1667, 1), QPointF(1, 1)});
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

qreal accelerate(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t;
}

qreal decelerate(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    const qreal u = 1 - t;
    return 1 - u * u * u;
}

qreal accelerateDecelerate(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return std::cos((t + 1) * M_PI) / 2 + 0.5;
}

qreal accelerateQuad(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t;
}

qreal decelerateQuad(qreal t)
{
    t = std::clamp(t, 0.0, 1.0);
    return 1 - (1 - t) * (1 - t);
}

qreal progress(qreal elapsed, qreal delay, qreal duration)
{
    if (duration <= 0) {
        return elapsed >= delay ? 1 : 0;
    }
    return std::clamp((elapsed - delay) / duration, 0.0, 1.0);
}

qreal lerp(qreal from, qreal to, qreal t)
{
    return from + (to - from) * t;
}

void Spring::start(qreal from, qreal to, qreal velocity, qreal stiffness, qreal damping, qreal threshold)
{
    m_from = from;
    m_to = to;
    m_velocity = velocity;
    m_stiffness = stiffness;
    m_damping = damping;
    m_threshold = threshold;
}

qreal Spring::displacement(qreal t) const
{
    const qreal x0 = m_from - m_to;
    const qreal v0 = m_velocity;
    const qreal w0 = std::sqrt(m_stiffness);
    const qreal z = m_damping;
    if (z < 1) {
        const qreal a = z * w0;
        const qreal wd = w0 * std::sqrt(1 - z * z);
        const qreal b = (v0 + a * x0) / wd;
        return std::exp(-a * t) * (x0 * std::cos(wd * t) + b * std::sin(wd * t));
    }
    if (z == 1) {
        return (x0 + (v0 + w0 * x0) * t) * std::exp(-w0 * t);
    }
    const qreal root = std::sqrt(z * z - 1);
    const qreal r1 = -w0 * (z - root);
    const qreal r2 = -w0 * (z + root);
    const qreal c2 = (r1 * x0 - v0) / (r1 - r2);
    const qreal c1 = x0 - c2;
    return c1 * std::exp(r1 * t) + c2 * std::exp(r2 * t);
}

qreal Spring::value(qreal t) const
{
    return m_to + displacement(t);
}

qreal Spring::velocity(qreal t) const
{
    const qreal x0 = m_from - m_to;
    const qreal v0 = m_velocity;
    const qreal w0 = std::sqrt(m_stiffness);
    const qreal z = m_damping;
    if (z < 1) {
        const qreal a = z * w0;
        const qreal wd = w0 * std::sqrt(1 - z * z);
        const qreal b = (v0 + a * x0) / wd;
        return std::exp(-a * t) * ((b * wd - a * x0) * std::cos(wd * t) - (x0 * wd + a * b) * std::sin(wd * t));
    }
    if (z == 1) {
        const qreal c = v0 + w0 * x0;
        return (c - w0 * (x0 + c * t)) * std::exp(-w0 * t);
    }
    const qreal root = std::sqrt(z * z - 1);
    const qreal r1 = -w0 * (z - root);
    const qreal r2 = -w0 * (z + root);
    const qreal c2 = (r1 * x0 - v0) / (r1 - r2);
    const qreal c1 = x0 - c2;
    return c1 * r1 * std::exp(r1 * t) + c2 * r2 * std::exp(r2 * t);
}

bool Spring::settled(qreal t) const
{
    const qreal valueThreshold = m_threshold * 0.75;
    const qreal velocityThreshold = valueThreshold * 62.5;
    return std::abs(displacement(t)) < valueThreshold && std::abs(velocity(t)) < velocityThreshold;
}

}
