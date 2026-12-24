// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "geometry.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace kengine
{
struct Cover {
    Point at;
    std::shared_ptr<Buffer> picture;
};

struct CoverSearch {
    std::string pictures;
    std::string runtime;
    uint32_t owner = 0;
    int64_t now = 0;
};

std::shared_ptr<Buffer> bitmapFrom(std::span<const std::byte> file);
std::vector<Cover> takeCovers(const CoverSearch &search);
}
