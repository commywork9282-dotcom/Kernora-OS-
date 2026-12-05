// SPDX-FileCopyrightText: 2022 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0

#pragma once

namespace Kernora
{

static const char kRippleFragment[] = R"(
uniform vec2 in_center;
uniform vec2 in_size;
uniform float in_time;
uniform float in_distort_radial;
uniform float in_distort_xy;
uniform float in_fadeSparkle;
uniform float in_fadeFill;
uniform float in_fadeRing;
uniform float in_blur;
uniform float in_pixelDensity;
uniform vec4 in_color;
uniform float in_sparkle_strength;
uniform float in_mask;

in vec2 texcoord0;
out vec4 fragColor;

#include "colormanagement.glsl"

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

vec2 distort(vec2 p, float time, float distort_amount_radial,
    float distort_amount_xy) {
        float angle = atan(p.y, p.x);
          return p + vec2(sin(angle * 8.0 + time * 0.003 + 1.641),
                    cos(angle * 5.0 + 2.14 + time * 0.00412)) * distort_amount_radial
             + vec2(sin(p.x * 0.01 + time * 0.00215 + 0.8123),
                    cos(p.y * 0.01 + time * 0.005931)) * distort_amount_xy;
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
    vec2 p_distorted = distort(p, in_time, in_distort_radial, in_distort_xy);
    float radius = in_size.x * 0.5;
    float sparkleRing = soften(circleRing(p_distorted-in_center, radius), in_blur);
    float inside = soften(sdCircle(p_distorted-in_center, radius * 1.25), in_blur);
    float sparkle = sparkles(p - mod(p, in_pixelDensity * 0.8), in_time * 0.00175)
        * (1.-sparkleRing) * in_fadeSparkle;

    float rippleInsideAlpha = (1.-inside) * in_fadeFill;
    float rippleRingAlpha = (1.-sparkleRing) * in_fadeRing;
    float rippleAlpha = max(rippleInsideAlpha, rippleRingAlpha) * in_color.a;
    vec4 ripple = vec4(in_color.rgb, 1.0) * rippleAlpha;
    return mix(ripple, vec4(sparkle), sparkle * in_sparkle_strength);
}

void main(void)
{
    vec2 p = texcoord0;
    vec4 result = distance(p, in_center) > in_mask ? vec4(0.0) : clamp(ripple(p), 0.0, 1.0);
    result = sourceEncodingToNitsInDestinationColorspace(result);
    fragColor = nitsToDestinationEncoding(result);
}
)";

}
