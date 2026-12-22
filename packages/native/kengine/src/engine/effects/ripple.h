// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../wave.h"

namespace kengine::effects
{
inline constexpr double rippleDuration = 1750;

Wave waveAt(double elapsed, const Color &color);
}
