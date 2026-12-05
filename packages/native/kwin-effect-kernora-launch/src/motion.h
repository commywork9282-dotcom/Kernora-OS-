// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPointF>

#include <initializer_list>
#include <vector>

namespace Kernora
{

class Curve
{
public:
    Curve(std::initializer_list<QPointF> points);
    static Curve bezier(qreal x1, qreal y1, qreal x2, qreal y2);
    qreal at(qreal x) const;

private:
    std::vector<QPointF> m_points;
};

namespace Curves
{
const Curve &emphasized();
const Curve &appOpenX();
const Curve &standardDecelerate();
const Curve &standardAccelerate();
const Curve &splashIcon();
const Curve &splashMask();
const Curve &alphaOut();
const Curve &touchResponse();
const Curve &standard();
const Curve &linearOutSlowIn();
const Curve &fastOutSlowIn();
const Curve &fastOutLinearIn();
const Curve &fastOutSlowInReverse();
}

qreal accelerate(qreal t);
qreal decelerate(qreal t);
qreal accelerateDecelerate(qreal t);
qreal accelerateQuad(qreal t);
qreal decelerateQuad(qreal t);
qreal progress(qreal elapsed, qreal delay, qreal duration);
qreal lerp(qreal from, qreal to, qreal t);

class Spring
{
public:
    void start(qreal from, qreal to, qreal velocity, qreal stiffness, qreal damping, qreal threshold);
    qreal value(qreal seconds) const;
    qreal velocity(qreal seconds) const;
    bool settled(qreal seconds) const;

private:
    qreal displacement(qreal seconds) const;

    qreal m_to = 0;
    qreal m_from = 0;
    qreal m_velocity = 0;
    qreal m_stiffness = 1;
    qreal m_damping = 1;
    qreal m_threshold = 1;
};

}
