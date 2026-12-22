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
}

bool sealedPicture(int memory, uint32_t width, uint32_t height)
{
    constexpr int required = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE;
    const int seals = fcntl(memory, F_GET_SEALS);
    struct stat info {};
    return width && height && width <= largestArt && height <= largestArt && seals >= 0 && (seals & required) == required && fstat(memory, &info) == 0
        && info.st_size == static_cast<off_t>(width) * height * 4;
}

std::shared_ptr<Buffer> artFrom(const kdp::UniqueFd &memory, uint32_t side)
{
    if (!sealedPicture(memory.get(), side, side)) {
        return nullptr;
    }
    const size_t size = size_t{side} * side * 4;
    void *pixels = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, memory.get(), 0);
    if (pixels == MAP_FAILED) {
        return nullptr;
    }
    auto art = std::make_shared<Art>(side, pixels);
    munmap(pixels, size);
    return art;
}
}
