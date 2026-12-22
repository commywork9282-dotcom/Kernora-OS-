// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "motion.h"

using namespace kdengine;

static constexpr Nanoseconds ms = 1000000;

static Sample integrate(const Spring &spring, double offset, double velocity, double seconds)
{
    const double damping = 2 * spring.dampingRatio * std::sqrt(spring.stiffness);
    const int steps = 200000;
    const double step = seconds / steps;
    for (int i = 0; i < steps; ++i) {
        const double middleVelocity = velocity + step / 2 * (-spring.stiffness * offset - damping * velocity);
        const double middleOffset = offset + step / 2 * velocity;
        velocity += step * (-spring.stiffness * middleOffset - damping * middleVelocity);
        offset += step * middleVelocity;
    }
    return {offset, velocity};
}

CASE("the exact spring matches the equation of motion")
{
    for (const double ratio : {0.2, 0.55, 0.8, 0.9999999, 1.0, 1.3, 3.0}) {
        for (const double stiffness : {50.0, 380.0, 1500.0}) {
            for (const double seconds : {0.016, 0.1, 0.35}) {
                const Sample exact = solveSpring({stiffness, ratio}, -120, 900, seconds);
                const Sample steps = integrate({stiffness, ratio}, -120, 900, seconds);
                NEAR(exact.value, steps.value, 0.01);
                NEAR(exact.velocity, steps.velocity, 0.5);
            }
        }
    }
}

CASE("a spring starts where it was and ends at the target")
{
    Motion motion(100);
    motion.spring({380, 0.8}, 400, 0, 0, 0);
    NEAR(motion.at(0).value, 100, 1e-9);
    NEAR(motion.at(0).velocity, 0, 1e-9);
    NEAR(motion.at(2000 * ms).value, 400, 1e-3);
    CHECK(!motion.settled(50 * ms, 0.1));
    CHECK(motion.settled(2000 * ms, 0.1));
}

CASE("a new target keeps the place and the speed")
{
    Motion motion(0);
    motion.spring({380, 0.8}, 500, 0, 0, 0);
    const Sample before = motion.at(90 * ms);
    CHECK(before.velocity > 500);
    motion.spring({200, 1}, 0, std::nullopt, 90 * ms, 0);
    NEAR(motion.at(90 * ms).value, before.value, 1e-9);
    NEAR(motion.at(90 * ms).velocity, before.velocity, 1e-9);
    CHECK(motion.at(95 * ms).value > before.value);
    NEAR(motion.at(4000 * ms).value, 0, 1e-3);
}

CASE("a given speed replaces the current one")
{
    Motion motion(0);
    motion.spring({380, 1}, 0, -2000, 0, 0);
    CHECK(motion.at(20 * ms).value < -20);
    NEAR(motion.at(3000 * ms).value, 0, 1e-3);
}

CASE("a passing spring is not settled at the target")
{
    Motion motion(0);
    motion.spring({380, 0.3}, 100, 0, 0, 0);
    int crossings = 0;
    for (Nanoseconds now = 0; now < 1000 * ms; now += ms / 10) {
        if (std::abs(motion.at(now).value - 100) < 0.1) {
            ++crossings;
            if (std::abs(motion.at(now).velocity) > 10) {
                CHECK(!motion.settled(now, 0.1));
            }
        }
    }
    CHECK(crossings > 0);
}

CASE("the frame rate does not change the path")
{
    Motion once(0);
    once.spring({700, 0.7}, 300, 0, 0, 0);
    Motion often(0);
    often.spring({700, 0.7}, 300, 0, 0, 0);
    for (Nanoseconds now = 0; now < 120 * ms; now += 3 * ms) {
        often.at(now);
    }
    CHECK(once.at(120 * ms).value == often.at(120 * ms).value);
}

CASE("curves follow the CSS definition")
{
    const Curve standard{300 * ms, 0.2, 0, 0, 1};
    NEAR(solveCurve(standard, 0), 0, 1e-12);
    NEAR(solveCurve(standard, 1), 1, 1e-12);
    const Curve linear{300 * ms, 0.25, 0.25, 0.75, 0.75};
    const Curve ease{300 * ms, 0.25, 0.1, 0.25, 1};
    for (double at = 0; at <= 1; at += 0.05) {
        NEAR(solveCurve(linear, at), at, 1e-6);
    }
    NEAR(solveCurve(ease, 0.5), 0.8024, 0.0005);
    NEAR(solveCurve({0, 0.42, 0, 0.58, 1}, 0.25), 0.1292, 0.0005);
    double last = 0;
    for (double at = 0; at <= 1; at += 0.001) {
        const double value = solveCurve(standard, at);
        CHECK(value >= last - 1e-9);
        last = value;
    }
}

CASE("delays hold the value, a curve ends exactly on time")
{
    Motion motion(10);
    motion.curve({200 * ms, 0.2, 0, 0, 1}, 20, 0, 50 * ms);
    CHECK(motion.at(49 * ms).value == 10);
    CHECK(!motion.settled(49 * ms, 0.1));
    CHECK(motion.at(150 * ms).value > 10 && motion.at(150 * ms).value < 20);
    CHECK(!motion.settled(249 * ms, 0.1));
    CHECK(motion.settled(250 * ms, 0.1));
    CHECK(motion.at(250 * ms).value == 20);
}

CASE("a curve hands its speed to a spring")
{
    Motion motion(0);
    motion.curve({200 * ms, 0.25, 0.25, 0.75, 0.75}, 200, 0, 0);
    NEAR(motion.at(100 * ms).velocity, 1000, 1);
    motion.spring({380, 1}, 0, std::nullopt, 100 * ms, 0);
    NEAR(motion.at(100 * ms).velocity, 1000, 1);
}

CHECK_MAIN
