// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

namespace kengine
{
enum class Weakness : uint32_t {
    Red,
    Green,
    Blue,
};

std::array<float, 9> helpFor(Weakness weakness, float strength);
std::array<float, 9> greyFor(float strength);
}
