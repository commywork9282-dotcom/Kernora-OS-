// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Kernora
{

struct Kawase
{
    static constexpr int kMaxPasses = 3;
    static constexpr int kInputScale = 4;
    static constexpr double kRadiusToSigma = 0.57735;
    static constexpr double kPassStep = 2.5;

    int passes = 0;
    double step = 0;
    std::array<double, kMaxPasses> alpha{};

    explicit Kawase(double blurRadius)
    {
        const double radius = std::max(0.0, blurRadius) * kRadiusToSigma / kInputScale;
        const double depth = std::min(double(kMaxPasses), radius / kPassStep);
        passes = std::min(kMaxPasses, int(std::ceil(depth)));
        double sumRadius = 0;
        double sumStep = 0;
        for (int i = 0; i < passes; ++i) {
            alpha[i] = std::min(1.0, depth - i);
            sumRadius += std::pow(std::pow(2.0, i - 1) * alpha[i] * M_SQRT2, 2);
            sumStep += std::pow(std::pow(2.0, i) * alpha[i], 2);
        }
        if (sumStep > 0) {
            step = std::sqrt(std::max(0.0, radius * radius - sumRadius) / sumStep);
        }
    }

    double reach() const
    {
        double sum = kInputScale * std::pow(2.0, passes + 1);
        for (int i = 0; i < passes; ++i) {
            sum += kInputScale * std::pow(2.0, i) * step;
        }
        return std::ceil(sum);
    }
};

inline constexpr char kShaderCommon[] = R"(
uniform sampler2D sampler;
uniform vec2 sourceSize;
uniform vec2 targetSize;
out vec4 fragColor;

vec3 at(vec2 p)
{
    return texture(sampler, vec2(p.x, sourceSize.y - p.y) / sourceSize).rgb;
}

vec2 here()
{
    return vec2(gl_FragCoord.x, targetSize.y - gl_FragCoord.y);
}
)";

inline constexpr char kShaderShrink[] = R"(
void main()
{
    vec2 p = here();
    vec3 c = at((p + vec2(0.25, 0.25)) * 4.0);
    c += at((p + vec2(0.25, -0.25)) * 4.0);
    c += at((p + vec2(-0.25, -0.25)) * 4.0);
    c += at((p + vec2(-0.25, 0.25)) * 4.0);
    fragColor = vec4(c * 0.25, 1.0);
}
)";

inline constexpr char kShaderDown[] = R"(
void main()
{
    vec2 p = here();
    vec3 c = at(p * 2.0) * 4.0;
    c += at((p + vec2(0.5, 0.5)) * 2.0);
    c += at((p + vec2(0.5, -0.5)) * 2.0);
    c += at((p + vec2(-0.5, -0.5)) * 2.0);
    c += at((p + vec2(-0.5, 0.5)) * 2.0);
    fragColor = vec4(c * 0.125, 1.0);
}
)";

inline constexpr char kShaderUp[] = R"(
uniform float blurStep;

void main()
{
    vec2 p = here();
    vec3 c = at(p * 0.5);
    c += at((p + vec2(1.0, 0.0) * blurStep) * 0.5);
    c += at((p + vec2(0.623489802, 0.781831482) * blurStep) * 0.5);
    c += at((p + vec2(-0.222520934, 0.974927912) * blurStep) * 0.5);
    c += at((p + vec2(-0.900968868, 0.433883739) * blurStep) * 0.5);
    c += at((p + vec2(0.900968868, -0.433883739) * blurStep) * 0.5);
    c += at((p + vec2(-0.222520934, -0.974927912) * blurStep) * 0.5);
    c += at((p + vec2(-0.623489802, -0.781831482) * blurStep) * 0.5);
    fragColor = vec4(c * 0.125, 1.0);
}
)";

inline constexpr char kShaderFinal[] = R"(
in vec2 texcoord0;
uniform vec2 pivot;
uniform float zoom;
uniform vec4 box;
uniform float corner;
uniform float strength;

void main()
{
    vec2 p = (texcoord0 - pivot) / zoom + pivot;
    p = targetSize - abs(targetSize - abs(p));
    float cover = 1.0;
    if (corner >= 0.0) {
        vec2 q = abs(texcoord0 - box.xy) - box.zw + corner;
        float distance = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - corner;
        cover = clamp(0.5 - distance, 0.0, 1.0);
    }
    fragColor = vec4(at(p * 0.25), 1.0) * cover * strength;
}
)";

}
