// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pictures.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string_view>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr size_t longestBlock = 65535;

class Writer
{
public:
    void byte(uint32_t value)
    {
        m_data.push_back(static_cast<std::byte>(value & 255));
    }
    void word(uint32_t value)
    {
        for (const unsigned shift : {24u, 16u, 8u, 0u}) {
            byte(value >> shift);
        }
    }
    void text(std::string_view value)
    {
        for (const char letter : value) {
            byte(static_cast<unsigned char>(letter));
        }
    }
    void wide(std::string_view value)
    {
        word(static_cast<uint32_t>(value.size() * 2));
        for (const char letter : value) {
            byte(0);
            byte(static_cast<unsigned char>(letter));
        }
    }
    void append(std::span<const std::byte> data)
    {
        m_data.insert(m_data.end(), data.begin(), data.end());
    }
    void reserve(size_t more)
    {
        m_data.reserve(m_data.size() + more);
    }
    size_t size() const
    {
        return m_data.size();
    }
    std::span<const std::byte> since(size_t start) const
    {
        return std::span(m_data).subspan(start);
    }
    std::vector<std::byte> take()
    {
        return std::move(m_data);
    }

private:
    std::vector<std::byte> m_data;
};

constexpr std::array<uint32_t, 256> checkTable = [] {
    std::array<uint32_t, 256> table{};
    for (uint32_t index = 0; index < table.size(); ++index) {
        uint32_t value = index;
        for (int bit = 0; bit < 8; ++bit) {
            value = value & 1 ? 0xedb88320u ^ (value >> 1) : value >> 1;
        }
        table[index] = value;
    }
    return table;
}();

uint32_t blockCheck(std::span<const std::byte> data)
{
    uint32_t value = ~0u;
    for (const std::byte each : data) {
        value = checkTable[(value ^ std::to_integer<uint32_t>(each)) & 255] ^ (value >> 8);
    }
    return ~value;
}

uint32_t streamCheck(std::span<const std::byte> data)
{
    constexpr uint32_t base = 65521;
    constexpr size_t run = 5552;
    uint32_t low = 1;
    uint32_t high = 0;
    while (!data.empty()) {
        for (const std::byte each : data.first(std::min(run, data.size()))) {
            low += std::to_integer<uint32_t>(each);
            high += low;
        }
        low %= base;
        high %= base;
        data = data.subspan(std::min(run, data.size()));
    }
    return high << 16 | low;
}

template<typename Fill>
void block(Writer &out, std::string_view name, size_t length, Fill fill)
{
    out.word(static_cast<uint32_t>(length));
    const size_t start = out.size();
    out.text(name);
    fill();
    out.word(blockCheck(out.since(start)));
}

std::vector<std::byte> rows(const PictureSize &size, std::span<const uint32_t> points)
{
    std::vector<std::byte> data;
    data.reserve(size_t{size.height} * (size_t{size.width} * 4 + 1));
    for (size_t at = 0; at < points.size(); ++at) {
        if (at % size.width == 0) {
            data.push_back(std::byte{0});
        }
        const uint32_t point = points[at];
        const uint32_t alpha = point >> 24;
        for (const unsigned shift : {16u, 8u, 0u}) {
            const uint32_t light = point >> shift & 255;
            data.push_back(static_cast<std::byte>(alpha ? std::min((light * 255 + alpha / 2) / alpha, 255u) : 0));
        }
        data.push_back(static_cast<std::byte>(alpha));
    }
    return data;
}

void picture(Writer &out, const PictureSize &size, std::span<const uint32_t> points)
{
    const std::vector<std::byte> data = rows(size, points);
    const size_t blocks = (data.size() + longestBlock - 1) / longestBlock;
    out.reserve(data.size() + blocks * 5 + 128);
    out.append(std::as_bytes(std::span("\x89PNG\r\n\x1a\n", 8)));
    block(out, "IHDR", 13, [&] {
        out.word(size.width);
        out.word(size.height);
        for (const uint32_t value : {8u, 6u, 0u, 0u, 0u}) {
            out.byte(value);
        }
    });
    block(out, "IDAT", data.size() + blocks * 5 + 6, [&] {
        out.byte(0x78);
        out.byte(0x01);
        for (std::span<const std::byte> rest = data; !rest.empty();) {
            const auto length = static_cast<uint32_t>(std::min(rest.size(), longestBlock));
            out.byte(length == rest.size());
            out.byte(length);
            out.byte(length >> 8);
            out.byte(~length);
            out.byte(~length >> 8);
            out.append(rest.first(length));
            rest = rest.subspan(length);
        }
        out.word(streamCheck(data));
    });
    block(out, "IEND", 0, [] {});
}

uint64_t pointsOf(std::span<const PictureSize> sizes)
{
    uint64_t points = 0;
    for (const PictureSize &size : sizes) {
        points += uint64_t{size.width} * size.height;
    }
    return points;
}
}

std::span<const std::byte> Pictures::shapes() const
{
    return std::as_bytes(std::span(sizes));
}

kdp::UniqueFd Pictures::copy() const
{
    return kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 3));
}

size_t largestOf(std::span<const PictureSize> sizes)
{
    size_t found = 0;
    for (size_t at = 1; at < sizes.size(); ++at) {
        if (sizes[at].width >= sizes[found].width && sizes[at].height >= sizes[found].height) {
            found = at;
        }
    }
    return found;
}

size_t nearestTo(std::span<const PictureSize> sizes, uint32_t width, uint32_t height)
{
    size_t found = largestOf(sizes);
    for (size_t at = 0; at < sizes.size(); ++at) {
        const PictureSize &size = sizes[at];
        if (size.width >= width && size.width < sizes[found].width && size.height >= height && size.height < sizes[found].height) {
            found = at;
        }
    }
    return found;
}

kdp::UniqueFd sealedMemory(std::span<const std::byte> data)
{
    kdp::UniqueFd memory(memfd_create("kdp-icon", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (!memory || data.empty()) {
        return {};
    }
    while (!data.empty()) {
        const ssize_t written = write(memory.get(), data.data(), data.size());
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return {};
        }
        data = data.subspan(static_cast<size_t>(written));
    }
    if (fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL) < 0) {
        return {};
    }
    return memory;
}

std::optional<std::vector<PictureSize>> pictureSizes(std::span<const std::byte> shapes)
{
    if (shapes.empty() || shapes.size() % sizeof(PictureSize) || shapes.size() / sizeof(PictureSize) > mostPictures) {
        return std::nullopt;
    }
    std::vector<PictureSize> sizes(shapes.size() / sizeof(PictureSize));
    std::memcpy(sizes.data(), shapes.data(), shapes.size());
    const bool sane = std::ranges::all_of(sizes, [](const PictureSize &size) {
        return size.width && size.height && size.width <= largestPicture && size.height <= largestPicture && size.scale && size.scale <= largestPicture;
    });
    return sane && pointsOf(sizes) <= mostPicturePoints ? std::optional(std::move(sizes)) : std::nullopt;
}

std::optional<std::vector<uint32_t>> picturePoints(const Pictures &pictures)
{
    std::vector<uint32_t> points(static_cast<size_t>(pointsOf(pictures.sizes)));
    const auto data = std::as_writable_bytes(std::span(points));
    size_t done = 0;
    while (done < data.size()) {
        const ssize_t got = pread(pictures.memory.get(), data.data() + done, data.size() - done, static_cast<off_t>(done));
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            return std::nullopt;
        }
        done += static_cast<size_t>(got);
    }
    return points;
}

std::vector<std::byte> packedIcon(const Pictures &pictures)
{
    constexpr uint32_t nothing = 0xffffffff;
    Writer out;
    const auto points = picturePoints(pictures);
    if (!points || pictures.sizes.empty()) {
        out.word(nothing);
        return out.take();
    }
    out.wide("QPixmapIconEngine");
    out.word(static_cast<uint32_t>(pictures.sizes.size()));
    std::span<const uint32_t> rest(*points);
    for (const PictureSize &size : pictures.sizes) {
        const size_t count = size_t{size.width} * size.height;
        out.word(1);
        picture(out, size, rest.first(count));
        rest = rest.subspan(count);
        out.word(nothing);
        out.word(size.width);
        out.word(size.height);
        out.word(0);
        out.word(1);
    }
    return out.take();
}
}
