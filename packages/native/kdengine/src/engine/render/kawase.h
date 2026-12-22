// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace kdengine
{
struct Kawase {
    static constexpr int maxPasses = 3;
    static constexpr int inputScale = 4;
    static constexpr double radiusToSigma = 0.57735;
    static constexpr double passStep = 2.5;

    int passes = 0;
    double step = 0;
    std::array<double, maxPasses> alpha{};

    explicit Kawase(double blurRadius)
    {
        const double radius = std::max(0.0, blurRadius) * radiusToSigma / inputScale;
        const double depth = std::min(double(maxPasses), radius / passStep);
        passes = std::min(maxPasses, int(std::ceil(depth)));
        double sumRadius = 0;
        double sumStep = 0;
        for (int i = 0; i < passes; ++i) {
            alpha[i] = std::min(1.0, depth - i);
            sumRadius += std::pow(std::pow(2.0, i - 1) * alpha[i] * std::sqrt(2.0), 2);
            sumStep += std::pow(std::pow(2.0, i) * alpha[i], 2);
        }
        if (sumStep > 0) {
            step = std::sqrt(std::max(0.0, radius * radius - sumRadius) / sumStep);
        }
    }

    double reach() const
    {
        double sum = inputScale * std::pow(2.0, passes + 1);
        for (int i = 0; i < passes; ++i) {
            sum += inputScale * std::pow(2.0, i) * step;
        }
        return std::ceil(sum);
    }
};

namespace shaders
{
inline constexpr char filterHead[] = R"(#version 300 es
precision highp float;
uniform sampler2D source;
uniform vec2 sourceSize;
out vec4 result;

vec3 at(vec2 p)
{
    return texture(source, p / sourceSize).rgb;
}
)";

inline constexpr char shrink[] = R"(
void main()
{
    vec2 p = gl_FragCoord.xy;
    vec3 c = at((p + vec2(0.25, 0.25)) * 4.0);
    c += at((p + vec2(0.25, -0.25)) * 4.0);
    c += at((p + vec2(-0.25, -0.25)) * 4.0);
    c += at((p + vec2(-0.25, 0.25)) * 4.0);
    result = vec4(c * 0.25, 1.0);
}
)";

inline constexpr char down[] = R"(
void main()
{
    vec2 p = gl_FragCoord.xy;
    vec3 c = at(p * 2.0) * 4.0;
    c += at((p + vec2(0.5, 0.5)) * 2.0);
    c += at((p + vec2(0.5, -0.5)) * 2.0);
    c += at((p + vec2(-0.5, -0.5)) * 2.0);
    c += at((p + vec2(-0.5, 0.5)) * 2.0);
    result = vec4(c * 0.125, 1.0);
}
)";

inline constexpr char up[] = R"(
uniform float blurStep;

void main()
{
    vec2 p = gl_FragCoord.xy;
    vec3 c = at(p * 0.5);
    c += at((p + vec2(1.0, 0.0) * blurStep) * 0.5);
    c += at((p + vec2(0.623489802, 0.781831482) * blurStep) * 0.5);
    c += at((p + vec2(-0.222520934, 0.974927912) * blurStep) * 0.5);
    c += at((p + vec2(-0.900968868, 0.433883739) * blurStep) * 0.5);
    c += at((p + vec2(0.900968868, -0.433883739) * blurStep) * 0.5);
    c += at((p + vec2(-0.222520934, -0.974927912) * blurStep) * 0.5);
    c += at((p + vec2(-0.623489802, -0.781831482) * blurStep) * 0.5);
    result = vec4(c * 0.125, 1.0);
}
)";
}
}
