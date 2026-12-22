// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"

#include <memory>
#include <sys/types.h>

namespace kdengine
{
struct DmaFormat {
    uint32_t format;
    uint32_t padding = 0;
    uint64_t modifier;
};
static_assert(sizeof(DmaFormat) == 16);

class DmaBufImporter
{
public:
    virtual ~DmaBufImporter() = default;
    virtual dev_t device() const = 0;
    virtual std::span<const DmaFormat> formats() const = 0;
    virtual std::unique_ptr<DmaTexture> import(const DmaBuffer &buffer) const = 0;
};

struct DmaBufFeedback {
    explicit DmaBufFeedback(const DmaBufImporter &from);
    kdp::UniqueFd openTable() const;
    const DmaBufImporter &importer;
    kdp::UniqueFd table;
};

class DmaBufImage
{
public:
    enum class Result { More, Ready, BadValue, Failed };

    explicit DmaBufImage(DmaBuffer buffer);
    Result add(const DmaBufImporter &importer, DmaPlane plane);
    bool complete() const;
    bool readyToRead() const;
    const DmaBuffer &buffer() const;
    const DmaTexture *texture() const;

private:
    DmaBuffer m_buffer;
    uint32_t m_received = 0;
    bool m_failed = false;
    std::unique_ptr<DmaTexture> m_texture;
};
}
