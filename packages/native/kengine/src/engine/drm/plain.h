// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "region.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace kengine::drm
{
class PlainPicture
{
public:
    static std::unique_ptr<PlainPicture> create(int fd, uint32_t width, uint32_t height, uint32_t format);
    ~PlainPicture();
    PlainPicture(const PlainPicture &) = delete;
    PlainPicture &operator=(const PlainPicture &) = delete;

    uint32_t handle() const { return m_handle; }
    uint32_t frame() const { return m_frame; }
    void clear();
    void fill(std::span<const uint32_t> pixels);
    void take(std::span<const uint32_t> colours, const Box &area);

private:
    PlainPicture(int fd, uint32_t handle, uint32_t width, uint32_t height, uint32_t pitch, size_t bytes);

    int m_fd;
    uint32_t m_handle;
    uint32_t m_frame = 0;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_pitch;
    size_t m_bytes;
    std::byte *m_memory = nullptr;
};

void swapRedAndBlue(std::span<const uint32_t> from, std::span<uint32_t> to);
}
