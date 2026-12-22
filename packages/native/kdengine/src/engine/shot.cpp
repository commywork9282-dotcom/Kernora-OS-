// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shot.h"

#include <bit>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

namespace kdengine
{
namespace
{
constexpr uint32_t largestSide = 16384;

uint32_t swapped(uint32_t pixel)
{
    return (pixel & 0xff00ff00) | (pixel & 0xff) << 16 | (pixel >> 16 & 0xff);
}
}

std::shared_ptr<SharedCanvas> SharedCanvas::map(const kdp::UniqueFd &memory, uint32_t width, uint32_t height, uint32_t stride)
{
    if (!width || !height || width > largestSide || height > largestSide || stride < width * 4 || stride > largestSide * 16 || stride % 4) {
        return nullptr;
    }
    const size_t bytes = size_t{stride} * height;
    const int seals = fcntl(memory.get(), F_GET_SEALS);
    struct stat info {};
    if (seals < 0 || !(seals & F_SEAL_SHRINK) || fstat(memory.get(), &info) < 0 || info.st_size < 0 || static_cast<uint64_t>(info.st_size) < bytes) {
        return nullptr;
    }
    void *mapped = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, memory.get(), 0);
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    return std::shared_ptr<SharedCanvas>(new SharedCanvas(mapped, width, height, stride));
}

SharedCanvas::SharedCanvas(void *memory, uint32_t width, uint32_t height, uint32_t stride)
    : m_memory(static_cast<std::byte *>(memory))
    , m_width(width)
    , m_height(height)
    , m_stride(stride)
{
}

SharedCanvas::~SharedCanvas()
{
    munmap(m_memory, size_t{m_stride} * m_height);
}

int SharedCanvas::width() const
{
    return static_cast<int>(m_width);
}

int SharedCanvas::height() const
{
    return static_cast<int>(m_height);
}

void SharedCanvas::fill(std::span<const uint8_t> rgba)
{
    static_assert(std::endian::native == std::endian::little);
    const size_t row = size_t{m_width} * 4;
    if (rgba.size() < row * m_height) {
        return;
    }
    std::vector<uint32_t> line(m_width);
    for (uint32_t y = 0; y < m_height; ++y) {
        std::memcpy(line.data(), rgba.data() + y * row, row);
        for (uint32_t &pixel : line) {
            pixel = swapped(pixel);
        }
        std::memcpy(m_memory + size_t{y} * m_stride, line.data(), row);
    }
}
}
