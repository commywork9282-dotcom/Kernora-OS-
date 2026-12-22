// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"

#include <memory>
#include <optional>

namespace kengine
{
inline constexpr uint32_t largestArt = 512;

bool sealedPicture(int memory, uint32_t width, uint32_t height);
std::shared_ptr<Buffer> artFrom(const kdp::UniqueFd &memory, uint32_t side);
}
