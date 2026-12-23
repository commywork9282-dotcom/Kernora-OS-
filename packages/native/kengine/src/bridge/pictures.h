// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace bridge
{
inline constexpr uint32_t largestPicture = 1024;
inline constexpr size_t mostPictures = 32;
inline constexpr uint64_t mostPicturePoints = uint64_t{4} << 20;
inline constexpr std::array<int, 5> iconSides{16, 32, 48, 64, 128};

struct PictureSize {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t scale = 1;
};

struct Pictures {
    kdp::UniqueFd memory;
    std::vector<PictureSize> sizes;

    std::span<const std::byte> shapes() const;
    kdp::UniqueFd copy() const;
};

size_t largestOf(std::span<const PictureSize> sizes);
size_t nearestTo(std::span<const PictureSize> sizes, uint32_t width, uint32_t height);
kdp::UniqueFd sealedMemory(std::span<const std::byte> data);
std::optional<std::vector<PictureSize>> pictureSizes(std::span<const std::byte> shapes);
std::optional<std::vector<uint32_t>> picturePoints(const Pictures &pictures);
std::vector<std::byte> packedIcon(const Pictures &pictures);
}
