// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "wire.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace kdengine
{
struct Pixels {
    std::span<const std::byte> data;
    uint32_t stride = 0;
    bool opaque = false;
};

struct DmaPlane {
    kdp::UniqueFd fd;
    uint32_t offset = 0;
    uint32_t stride = 0;
};

struct DmaBuffer {
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint64_t modifier;
    uint32_t count;
    std::array<DmaPlane, 4> planes{};
};

class DmaTexture
{
public:
    virtual ~DmaTexture() = default;
};

class Buffer
{
public:
    virtual ~Buffer() = default;
    virtual uint32_t width() const = 0;
    virtual uint32_t height() const = 0;
    virtual uint64_t revision() const
    {
        return 0;
    }
    virtual const Pixels *pixels() const
    {
        return nullptr;
    }
    virtual const DmaBuffer *dma() const
    {
        return nullptr;
    }
    virtual const DmaTexture *dmaTexture() const
    {
        return nullptr;
    }
};
}
