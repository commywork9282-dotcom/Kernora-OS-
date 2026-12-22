// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "vision.h"

#include <cstddef>

namespace kengine
{
namespace
{
using Matrix = std::array<double, 9>;

constexpr Matrix same{1, 0, 0, 0, 1, 0, 0, 0, 1};
constexpr Matrix toCones{17.8824, 43.5161, 4.11935, 3.45565, 27.1554, 3.86714, 0.0299566, 0.184309, 1.46709};
constexpr Matrix fromCones{0.0809444479, -0.130504409, 0.116721066, -0.0102485335, 0.0540193266, -0.113614708, -0.000365296938, -0.00412161469, 0.693511405};
constexpr Matrix spread{0, 0, 0, 0.7, 1, 0, 0.7, 0, 1};
constexpr std::array<Matrix, 3> losses{{
    {0, 2.02344, -2.52581, 0, 1, 0, 0, 0, 1},
    {1, 0, 0, 0.494207, 0, 1.24827, 0, 0, 1},
    {1, 0, 0, 0, 1, 0, -0.395913, 0.801109, 0},
}};

constexpr Matrix grey{0.2126, 0.7152, 0.0722, 0.2126, 0.7152, 0.0722, 0.2126, 0.7152, 0.0722};

constexpr Matrix times(const Matrix &a, const Matrix &b)
{
    Matrix result{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            for (std::size_t i = 0; i < 3; ++i) {
                result[row * 3 + column] += a[row * 3 + i] * b[i * 3 + column];
            }
        }
    }
    return result;
}

std::array<float, 9> blended(const Matrix &moved, float strength)
{
    std::array<float, 9> result{};
    for (std::size_t i = 0; i < 9; ++i) {
        result[i] = static_cast<float>(same[i] + strength * moved[i]);
    }
    return result;
}
}

std::array<float, 9> helpFor(Weakness weakness, float strength)
{
    Matrix unseen = times(fromCones, times(losses[static_cast<std::size_t>(weakness)], toCones));
    for (std::size_t i = 0; i < 9; ++i) {
        unseen[i] = same[i] - unseen[i];
    }
    return blended(times(spread, unseen), strength);
}

std::array<float, 9> greyFor(float strength)
{
    Matrix moved = grey;
    for (std::size_t i = 0; i < 9; ++i) {
        moved[i] -= same[i];
    }
    return blended(moved, strength);
}
}
