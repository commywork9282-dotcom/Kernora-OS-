// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "effects/easing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

using namespace kengine::effects;

namespace
{

double cubic(double a, double b, double c, double d, double t)
{
    const double u = 1 - t;
    return u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * d;
}

double segment(double x, const std::array<double, 4> &xs, const std::array<double, 4> &ys)
{
    double low = 0;
    double high = 1;
    for (int i = 0; i < 64; ++i) {
        const double mid = (low + high) / 2;
        if (cubic(xs[0], xs[1], xs[2], xs[3], mid) < x) {
            low = mid;
        } else {
            high = mid;
        }
    }
    return cubic(ys[0], ys[1], ys[2], ys[3], (low + high) / 2);
}

double bezier(double x1, double y1, double x2, double y2, double x)
{
    return segment(x, {0, x1, x2, 1}, {0, y1, y2, 1});
}

double emphasizedAt(double x)
{
    constexpr std::array<std::pair<double, double>, 7> points{{{0, 0}, {0.05, 0}, {0.133333, 0.06}, {0.166666, 0.4},
                                                               {0.208333, 0.82}, {0.25, 1}, {1, 1}}};
    constexpr int segments = (int(points.size()) - 1) / 3;
    for (int i = 0; i < segments; ++i) {
        const auto &p0 = points[i * 3];
        const auto &p1 = points[i * 3 + 1];
        const auto &p2 = points[i * 3 + 2];
        const auto &p3 = points[i * 3 + 3];
        if (x > p3.first && i + 1 < segments) {
            continue;
        }
        return segment(x, {p0.first, p1.first, p2.first, p3.first}, {p0.second, p1.second, p2.second, p3.second});
    }
    return 1;
}

void checkCurve(const Curve &curve)
{
    NEAR(curve.at(0), 0, 1e-9);
    NEAR(curve.at(1), 1, 1e-9);
    double last = curve.at(0);
    for (int i = 1; i <= 1000; ++i) {
        const double y = curve.at(i / 1000.0);
        CHECK(y >= last - 1e-9);
        last = y;
    }
    CHECK(curve.at(-0.5) == curve.at(0));
    CHECK(curve.at(1.5) == curve.at(1));
}

void checkSpring(double damping)
{
    Spring spring;
    spring.start(10, 100, 2, 100, damping, 1);
    NEAR(spring.value(0), 10, 1e-12);
    NEAR(spring.velocity(0), 2, 1e-9);
    CHECK(spring.settled(5));
    NEAR(spring.value(5), 100, 0.001);
    for (const double t : {0.05, 0.1, 0.3}) {
        const double h = 1e-6;
        const double numeric = (spring.value(t + h) - spring.value(t - h)) / (2 * h);
        const double exact = spring.velocity(t);
        CHECK(std::abs(numeric) > 1e-6);
        NEAR(exact, numeric, std::abs(numeric) * 1e-2);
    }
}

}

CASE("every curve rises from 0 to 1, never falls and clamps its input")
{
    for (const Curve *curve : {&Curves::emphasized(), &Curves::appOpenX(), &Curves::standardDecelerate(), &Curves::standardAccelerate(),
                               &Curves::splashIcon(), &Curves::splashMask(), &Curves::alphaOut(), &Curves::touchResponse(), &Curves::standard(),
                               &Curves::linearOutSlowIn(), &Curves::fastOutSlowIn(), &Curves::fastOutLinearIn(),
                               &Curves::fastOutSlowInReverse()}) {
        checkCurve(*curve);
    }
}

CASE("standard and emphasized agree with a fine bezier search")
{
    NEAR(Curves::standard().at(0.5), bezier(0.2, 0, 0, 1, 0.5), 1e-6);
    NEAR(Curves::emphasized().at(0.3), emphasizedAt(0.3), 1e-6);
}

CASE("spring with under, critical and over damping settles and matches its numeric derivative")
{
    for (const double damping : {0.95, 1.0, 1.2}) {
        checkSpring(damping);
    }
}

CASE("progress handles zero duration, before the delay and after the end")
{
    CHECK(progress(0.1, 0.2, 0) == 0);
    CHECK(progress(0.2, 0.2, 0) == 1);
    CHECK(progress(0.3, 0.2, 0) == 1);
    CHECK(progress(-1, 0, 0) == 0);
    CHECK(progress(0, 1, 2) == 0);
    CHECK(progress(0.5, 1, 2) == 0);
    NEAR(progress(2, 1, 2), 0.5, 1e-12);
    CHECK(progress(3, 1, 2) == 1);
    CHECK(progress(10, 1, 2) == 1);
}

CHECK_MAIN
