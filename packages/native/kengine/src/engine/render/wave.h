// SPDX-FileCopyrightText: 2022 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace kengine::shaders
{
inline constexpr char wave[] = R"(#version 300 es
precision highp float;
uniform vec2 center;
uniform float diameter;
uniform float time;
uniform float radial;
uniform float across;
uniform float fadeSparkle;
uniform float fadeFill;
uniform float fadeRing;
uniform float blurring;
uniform float density;
uniform vec4 tint;
uniform float strength;
out vec4 color;

float triangleNoise(vec2 n) {
    n  = fract(n * vec2(5.3987, 5.4421));
    n += dot(n.yx, n.xy + vec2(21.5351, 14.3137));
    float xy = n.x * n.y;
    return fract(xy * 95.4307) + fract(xy * 75.04961) - 1.0;
}

const float PI = 3.1415926535897932384626;

float sparkles(vec2 uv, float t) {
    float n = triangleNoise(uv);
    float s = 0.0;
    for (float i = 0.0; i < 4.0; i += 1.0) {
        float l = i * 0.01;
        float h = l + 0.1;
        float o = smoothstep(n - l, h, n);
        o *= abs(sin(PI * o * (t + 0.55 * i)));
        s += o;
    }
    return s;
}

vec2 distort(vec2 p, float now, float distort_amount_radial,
    float distort_amount_xy) {
        float angle = atan(p.y, p.x);
          return p + vec2(sin(angle * 8.0 + now * 0.003 + 1.641),
                    cos(angle * 5.0 + 2.14 + now * 0.00412)) * distort_amount_radial
             + vec2(sin(p.x * 0.01 + now * 0.00215 + 0.8123),
                    cos(p.y * 0.01 + now * 0.005931)) * distort_amount_xy;
}

float soften(float d, float blur) {
    float blurHalf = blur * 0.5;
    return smoothstep(-blurHalf, blurHalf, d);
}

float subtract(float outer, float inner) {
    return max(outer, -inner);
}

float sdCircle(vec2 p, float r) {
    return (length(p)-r) / r;
}

float circleRing(vec2 p, float radius) {
    float thicknessHalf = radius * 0.25;

    float outerCircle = sdCircle(p, radius + thicknessHalf);
    float innerCircle = sdCircle(p, radius);

    return subtract(outerCircle, innerCircle);
}

vec4 ripple(vec2 p) {
    vec2 p_distorted = distort(p, time, radial, across);
    float radius = diameter * 0.5;
    float sparkleRing = soften(circleRing(p_distorted-center, radius), blurring);
    float inside = soften(sdCircle(p_distorted-center, radius * 1.25), blurring);
    float sparkle = sparkles(p - mod(p, density * 0.8), time * 0.00175)
        * (1.-sparkleRing) * fadeSparkle;

    float rippleInsideAlpha = (1.-inside) * fadeFill;
    float rippleRingAlpha = (1.-sparkleRing) * fadeRing;
    float rippleAlpha = max(rippleInsideAlpha, rippleRingAlpha) * tint.a;
    vec4 ripple = vec4(tint.rgb, 1.0) * rippleAlpha;
    return mix(ripple, vec4(sparkle), sparkle * strength);
}

void main()
{
    vec2 p = gl_FragCoord.xy;
    color = distance(p, center) > diameter ? vec4(0.0) : clamp(ripple(p), 0.0, 1.0);
}
)";
}
