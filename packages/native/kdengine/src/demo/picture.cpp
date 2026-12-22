/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace demo {
namespace {

struct Color {
    float red;
    float green;
    float blue;
};

struct Circle {
    float x;
    float y;
    float radius;
    Color color;
};

constexpr std::array<Circle, 12> circles = {{
    {0.08f, 0.12f, 0.090f, {1.00f, 0.78f, 0.36f}},
    {0.24f, 0.06f, 0.060f, {0.98f, 0.45f, 0.30f}},
    {0.45f, 0.16f, 0.110f, {0.45f, 0.90f, 0.80f}},
    {0.66f, 0.08f, 0.070f, {0.55f, 0.55f, 1.00f}},
    {0.86f, 0.15f, 0.100f, {0.95f, 0.40f, 0.70f}},
    {0.12f, 0.42f, 0.130f, {0.30f, 0.65f, 0.95f}},
    {0.36f, 0.50f, 0.080f, {1.00f, 0.85f, 0.45f}},
    {0.58f, 0.38f, 0.060f, {0.55f, 0.85f, 0.45f}},
    {0.78f, 0.52f, 0.140f, {0.60f, 0.35f, 0.85f}},
    {0.20f, 0.80f, 0.100f, {0.95f, 0.60f, 0.35f}},
    {0.50f, 0.70f, 0.120f, {0.25f, 0.80f, 0.75f}},
    {0.84f, 0.86f, 0.090f, {0.85f, 0.45f, 0.65f}},
}};

float smoothstep(float from, float to, float value)
{
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t mixed(uint32_t under, float over, float amount, int shift)
{
    const float value = static_cast<float>(under >> shift & 0xff);
    return static_cast<uint32_t>(value + (over * 255.0f - value) * amount + 0.5f) << shift;
}

uint32_t mixed(uint32_t under, const Color &over, float amount)
{
    return mixed(under, over.red, amount, 16) | mixed(under, over.green, amount, 8) | mixed(under, over.blue, amount, 0);
}

void paint_circle(std::span<uint32_t> pixels, int width, int height, const Circle &circle)
{
    const float shortest = static_cast<float>(std::min(width, height));
    const float middle_x = circle.x * static_cast<float>(width);
    const float middle_y = circle.y * static_cast<float>(height);
    const float inner = circle.radius * 0.25f * shortest;
    const float outer = circle.radius * 1.20f * shortest;
    const int left = std::max(0, static_cast<int>(middle_x - outer));
    const int right = std::min(width, static_cast<int>(middle_x + outer) + 1);
    const int top = std::max(0, static_cast<int>(middle_y - outer));
    const int bottom = std::min(height, static_cast<int>(middle_y + outer) + 1);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float distance = std::hypot(static_cast<float>(x) + 0.5f - middle_x, static_cast<float>(y) + 0.5f - middle_y);
            const float amount = (1.0f - smoothstep(inner, outer, distance)) * 0.55f;
            if (amount > 0) {
                uint32_t &pixel = pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
                pixel = mixed(pixel, circle.color, amount);
            }
        }
    }
}

}

void paint_picture(kdp::ShmBuffer &buffer, uint32_t width, uint32_t height)
{
    constexpr Color start{0.10f, 0.31f, 0.70f};
    constexpr Color middle{0.22f, 0.28f, 0.66f};
    constexpr Color end{0.72f, 0.36f, 0.54f};
    const std::span pixels(reinterpret_cast<uint32_t *>(buffer.data().data()), static_cast<size_t>(width) * height);
    const uint32_t steps = width + height;
    std::vector<uint32_t> gradient(steps);
    for (uint32_t i = 0; i < steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        gradient[i] = mixed(mixed(mixed(0, start, 1), middle, smoothstep(0, 0.5f, t)), end, smoothstep(0.5f, 1, t));
    }
    for (uint32_t row = 0; row < height; ++row)
        std::copy_n(gradient.begin() + row, width, pixels.begin() + static_cast<ptrdiff_t>(row) * width);
    for (const Circle &circle : circles)
        paint_circle(pixels, static_cast<int>(width), static_cast<int>(height), circle);
}

}
