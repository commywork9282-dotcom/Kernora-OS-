// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "art.h"

#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <vector>

namespace kengine
{
namespace
{
class Art final : public Buffer
{
public:
    Art(uint32_t side, const void *from)
        : m_side(side)
        , m_data(size_t{side} * side * 4)
        , m_pixels{m_data, side * 4, false}
    {
        std::memcpy(m_data.data(), from, m_data.size());
    }
    uint32_t width() const override
    {
        return m_side;
    }
    uint32_t height() const override
    {
        return m_side;
    }
    const Pixels *pixels() const override
    {
        return &m_pixels;
    }

private:
    uint32_t m_side;
    std::vector<std::byte> m_data;
    Pixels m_pixels;
};

bool sealed(int memory, uint64_t size)
{
    constexpr int required = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE;
    const int seals = fcntl(memory, F_GET_SEALS);
    struct stat info {};
    return seals >= 0 && (seals & required) == required && fstat(memory, &info) == 0 && info.st_size >= 0 && static_cast<uint64_t>(info.st_size) == size;
}
}

std::shared_ptr<const Pictures> picturesFrom(kdp::UniqueFd memory, std::span<const std::byte> sizes)
{
    if (sizes.empty() || sizes.size() % sizeof(PictureSize) || sizes.size() / sizeof(PictureSize) > mostPictures) {
        return nullptr;
    }
    auto pictures = std::make_shared<Pictures>();
    pictures->sizes.resize(sizes.size() / sizeof(PictureSize));
    std::memcpy(pictures->sizes.data(), sizes.data(), sizes.size());
    uint64_t points = 0;
    for (const PictureSize &size : pictures->sizes) {
        if (!size.width || !size.height || size.width > largestPicture || size.height > largestPicture || !size.scale || size.scale > largestPicture) {
            return nullptr;
        }
        points += uint64_t{size.width} * size.height;
    }
    if (points > mostPicturePoints || !sealed(memory.get(), points * 4)) {
        return nullptr;
    }
    pictures->memory = std::move(memory);
    return pictures;
}

std::shared_ptr<Buffer> artFrom(const kdp::UniqueFd &memory, uint32_t side)
{
    const size_t size = size_t{side} * side * 4;
    if (!side || side > largestArt || !sealed(memory.get(), size)) {
        return nullptr;
    }
    void *pixels = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, memory.get(), 0);
    if (pixels == MAP_FAILED) {
        return nullptr;
    }
    auto art = std::make_shared<Art>(side, pixels);
    munmap(pixels, size);
    return art;
}
}
