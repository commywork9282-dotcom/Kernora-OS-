// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <variant>

namespace kdengine
{
using Nanoseconds = int64_t;

struct Sample {
    double value = 0;
    double velocity = 0;
};

struct Spring {
    double stiffness = 380;
    double dampingRatio = 1;
};

struct Curve {
    Nanoseconds duration = 0;
    double x1 = 0;
    double y1 = 0;
    double x2 = 1;
    double y2 = 1;
};

Sample solveSpring(const Spring &spring, double offset, double velocity, double seconds);
double solveCurve(const Curve &curve, double progress);

class Motion
{
public:
    explicit Motion(double value = 0);

    void jump(double value);
    void spring(const Spring &spring, double target, std::optional<double> velocity, Nanoseconds now, Nanoseconds delay);
    void curve(const Curve &curve, double target, Nanoseconds now, Nanoseconds delay);

    Sample at(Nanoseconds now) const;
    bool settled(Nanoseconds now, double threshold) const;
    bool moving() const;
    double target() const;
    void finish();

private:
    std::variant<std::monostate, Spring, Curve> m_kind;
    Sample m_from;
    double m_target = 0;
    Nanoseconds m_start = 0;
};
}
