// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace kengine
{
inline constexpr uint32_t largestArt = 512;
inline constexpr uint32_t largestPicture = 1024;
inline constexpr size_t mostPictures = 32;
inline constexpr uint64_t mostPicturePoints = uint64_t{4} << 20;

struct PictureSize {
    uint32_t width;
    uint32_t height;
    uint32_t scale;
};

struct Pictures {
    kdp::UniqueFd memory;
    std::vector<PictureSize> sizes;
};

std::shared_ptr<const Pictures> picturesFrom(kdp::UniqueFd memory, std::span<const std::byte> sizes);
std::shared_ptr<Buffer> artFrom(const kdp::UniqueFd &memory, uint32_t side);
}
