// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cover.h"

#include "settings.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>

namespace kengine
{
namespace
{
constexpr int64_t longestLogin = 30000;
constexpr int64_t oldestPicture = 20000;
constexpr int64_t clockSlack = 1000;
constexpr off_t largestFile = 64 << 20;
constexpr int64_t longestSide = 4096;
constexpr int farthest = 99999;
constexpr size_t headerSize = 54;
constexpr size_t mostCovers = 16;

class Bitmap final : public Buffer
{
public:
    Bitmap(uint32_t width, uint32_t height)
        : m_width(width)
        , m_height(height)
        , m_data(size_t{width} * height * 4)
        , m_pixels{m_data, width * 4, true}
    {
    }
    uint32_t width() const override { return m_width; }
    uint32_t height() const override { return m_height; }
    const Pixels *pixels() const override { return &m_pixels; }
    std::byte *row(int64_t y) { return m_data.data() + static_cast<size_t>(y) * m_width * 4; }

private:
    uint32_t m_width;
    uint32_t m_height;
    std::vector<std::byte> m_data;
    Pixels m_pixels;
};

uint32_t number(std::span<const std::byte> file, size_t at, size_t bytes)
{
    uint32_t value = 0;
    for (size_t i = 0; i < bytes; ++i) {
        value |= std::to_integer<uint32_t>(file[at + i]) << (i * 8);
    }
    return value;
}

std::optional<Point> placeOf(std::string_view name)
{
    constexpr std::string_view ending = ".bmp";
    if (!name.ends_with(ending)) {
        return std::nullopt;
    }
    name.remove_suffix(ending.size());
    int x = 0;
    int y = 0;
    const char *end = name.data() + name.size();
    const auto [middle, first] = std::from_chars(name.data(), end, x);
    if (first != std::errc{} || middle == end || *middle != '_') {
        return std::nullopt;
    }
    const auto [last, second] = std::from_chars(middle + 1, end, y);
    if (second != std::errc{} || last != end || std::abs(x) > farthest || std::abs(y) > farthest) {
        return std::nullopt;
    }
    return Point{static_cast<float>(x), static_cast<float>(y)};
}

std::vector<std::byte> contents(int file, off_t size)
{
    std::vector<std::byte> bytes(static_cast<size_t>(size));
    size_t have = 0;
    while (have < bytes.size()) {
        const ssize_t got = read(file, bytes.data() + have, bytes.size() - have);
        if (got <= 0) {
            break;
        }
        have += static_cast<size_t>(got);
    }
    bytes.resize(have);
    return bytes;
}
}

std::shared_ptr<Buffer> bitmapFrom(std::span<const std::byte> file)
{
    if (file.size() < headerSize || number(file, 0, 2) != 0x4d42 || number(file, 14, 4) < 40 || number(file, 26, 2) != 1 || number(file, 30, 4) != 0) {
        return nullptr;
    }
    const int64_t width = static_cast<int32_t>(number(file, 18, 4));
    const int64_t signedHeight = static_cast<int32_t>(number(file, 22, 4));
    const int64_t height = std::abs(signedHeight);
    const uint32_t bits = number(file, 28, 2);
    if (width <= 0 || height <= 0 || width > longestSide || height > longestSide || (bits != 24 && bits != 32)) {
        return nullptr;
    }
    const size_t start = number(file, 10, 4);
    const size_t step = bits / 8;
    const size_t stride = (static_cast<size_t>(width) * step + 3) / 4 * 4;
    if (start < headerSize || start > file.size() || file.size() - start < stride * static_cast<size_t>(height)) {
        return nullptr;
    }
    auto picture = std::make_shared<Bitmap>(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    for (int64_t y = 0; y < height; ++y) {
        const std::byte *from = file.data() + start + stride * static_cast<size_t>(y);
        std::byte *to = picture->row(signedHeight < 0 ? y : height - 1 - y);
        for (int64_t x = 0; x < width; ++x, from += step, to += 4) {
            std::copy_n(from, 3, to);
            to[3] = std::byte{255};
        }
    }
    return picture;
}

std::vector<Cover> takeCovers(const CoverSearch &search)
{
    const double opened = Settings::read({search.runtime + "/kernora-login"}).number("Login", "opened", 0);
    const int64_t begun = opened > 0 && opened <= static_cast<double>(search.now) ? static_cast<int64_t>(opened) : search.now;
    if (search.now - begun > longestLogin) {
        return {};
    }
    std::vector<Cover> covers;
    int64_t newest = 0;
    std::error_code problem;
    for (std::filesystem::directory_iterator entry(search.pictures, problem), end; !problem && entry != end && covers.size() < mostCovers; entry.increment(problem)) {
        const auto at = placeOf(entry->path().filename().string());
        const kdp::UniqueFd file(at ? open(entry->path().c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC) : -1);
        struct stat info {};
        if (!file || fstat(file.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != search.owner || info.st_mode & S_IWOTH || info.st_size <= 0
            || info.st_size > largestFile) {
            continue;
        }
        const int64_t changed = int64_t{info.st_mtim.tv_sec} * 1000 + info.st_mtim.tv_nsec / 1000000;
        if (changed < begun - oldestPicture || changed > search.now + clockSlack) {
            continue;
        }
        if (auto picture = bitmapFrom(contents(file.get(), info.st_size))) {
            covers.push_back({*at, std::move(picture)});
            newest = std::max(newest, changed);
        }
    }
    if (covers.empty()) {
        return {};
    }
    const std::string marker = search.runtime + "/kernora-cover";
    const std::string stamp = std::to_string(newest);
    std::string shown;
    if (std::ifstream(marker) >> shown && shown == stamp) {
        return {};
    }
    std::ofstream(marker, std::ios::trunc) << stamp << '\n';
    std::ranges::sort(covers, {}, [](const Cover &cover) { return std::tuple(cover.at.y, cover.at.x); });
    return covers;
}
}
