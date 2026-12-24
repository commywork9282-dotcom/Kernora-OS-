// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "region.h"
#include "wire.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace kengine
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
    mutable std::shared_ptr<void> scanout;
};

class Buffer
{
public:
    struct Step {
        std::weak_ptr<const Buffer> from;
        uint64_t revision = 0;
        Region parts;
    };

    virtual ~Buffer() = default;
    void follow(const std::shared_ptr<const Buffer> &last, const Region &parts);
    const std::vector<Step> &steps() const
    {
        return m_steps;
    }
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

private:
    std::vector<Step> m_steps;
};

inline bool sameOwner(const std::weak_ptr<const Buffer> &one, const std::weak_ptr<const Buffer> &other)
{
    return !one.owner_before(other) && !other.owner_before(one);
}
}
