// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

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
    int fd = -1;
    uint32_t offset = 0;
    uint32_t stride = 0;
    uint32_t format = 0;
    uint64_t modifier = 0;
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
    virtual const DmaPlane *dma() const
    {
        return nullptr;
    }
};
}
