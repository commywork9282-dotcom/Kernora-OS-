// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shared_image.h"

#include <drm_fourcc.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace kdengine
{
namespace
{
constexpr uint32_t largestSide = 16384;
}

std::shared_ptr<SharedImage> SharedImage::map(kdp::UniqueFd memory, const Shape &shape)
{
    const bool known = shape.format == DRM_FORMAT_ARGB8888 || shape.format == DRM_FORMAT_XRGB8888;
    if (!known || shape.width == 0 || shape.height == 0 || shape.width > largestSide || shape.height > largestSide || shape.stride % 4 || shape.offset % 4
        || shape.stride < shape.width * 4 || shape.stride > largestSide * 16) {
        return nullptr;
    }
    const size_t start = shape.offset - shape.offset % static_cast<size_t>(sysconf(_SC_PAGESIZE));
    const size_t end = shape.offset + size_t(shape.stride) * shape.height;
    const size_t bytes = end - start;
    const int seals = fcntl(memory.get(), F_GET_SEALS);
    struct stat info {};
    if (seals < 0 || !(seals & F_SEAL_SHRINK) || fstat(memory.get(), &info) < 0 || info.st_size < 0 || static_cast<uint64_t>(info.st_size) < end) {
        return nullptr;
    }
    void *mapped = mmap(nullptr, bytes, PROT_READ, MAP_SHARED, memory.get(), static_cast<off_t>(start));
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    return std::shared_ptr<SharedImage>(new SharedImage(mapped, bytes, shape.offset - start, shape));
}

SharedImage::SharedImage(void *memory, size_t bytes, size_t skipped, const Shape &shape)
    : m_memory(memory)
    , m_bytes(bytes)
    , m_shape(shape)
    , m_pixels{{static_cast<const std::byte *>(memory) + skipped, bytes - skipped}, shape.stride, shape.format == DRM_FORMAT_XRGB8888}
{
}

SharedImage::~SharedImage()
{
    munmap(m_memory, m_bytes);
}

const SharedImage::Shape &SharedImage::shape() const
{
    return m_shape;
}

const Pixels &SharedImage::pixels() const
{
    return m_pixels;
}

size_t SharedImage::bytes() const
{
    return m_bytes;
}
}
