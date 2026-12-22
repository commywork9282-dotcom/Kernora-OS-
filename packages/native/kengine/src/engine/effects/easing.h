// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <initializer_list>
#include <vector>

namespace kengine::effects
{

struct Knot {
    double x;
    double y;
};

class Curve
{
public:
    Curve(std::initializer_list<Knot> points);
    static Curve bezier(double x1, double y1, double x2, double y2);
    double at(double x) const;

private:
    std::vector<Knot> m_points;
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

double accelerate(double t);
double decelerate(double t);
double accelerateDecelerate(double t);
double accelerateQuad(double t);
double decelerateQuad(double t);
double progress(double elapsed, double delay, double duration);
double lerp(double from, double to, double t);

class Spring
{
public:
    void start(double from, double to, double velocity, double stiffness, double damping, double threshold);
    double value(double seconds) const;
    double velocity(double seconds) const;
    bool settled(double seconds) const;

private:
    double displacement(double seconds) const;

    double m_to = 0;
    double m_from = 0;
    double m_velocity = 0;
    double m_stiffness = 1;
    double m_damping = 1;
    double m_threshold = 1;
};

}
