// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "xcursor.h"

#include "popup.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace kengine
{
namespace
{
using Path = std::filesystem::path;
using Bytes = std::vector<std::byte>;

constexpr uint32_t magic = 0x72756358;
constexpr uint32_t imageType = 0xfffd0002;
constexpr uint32_t maxSide = 1024;
constexpr uint32_t maxEntries = 4096;
constexpr size_t maxFile = 32 << 20;
constexpr size_t maxIndex = 64 << 10;
constexpr Nanoseconds perMillisecond = 1000000;

constexpr std::array<std::array<const char *, 2>, lastCursorShape> shapeNames{{
    {"default", "left_ptr"}, {"context-menu", "left_ptr"}, {"help", "question_arrow"}, {"pointer", "hand2"},
    {"progress", "left_ptr_watch"}, {"wait", "watch"}, {"cell", "plus"}, {"crosshair", "cross"},
    {"text", "xterm"}, {"vertical-text", "xterm"}, {"alias", "dnd-link"}, {"copy", "dnd-copy"},
    {"move", "fleur"}, {"no-drop", "dnd-none"}, {"not-allowed", "crossed_circle"}, {"grab", "openhand"},
    {"grabbing", "closedhand"}, {"e-resize", "right_side"}, {"n-resize", "top_side"},
    {"ne-resize", "top_right_corner"}, {"nw-resize", "top_left_corner"}, {"s-resize", "bottom_side"},
    {"se-resize", "bottom_right_corner"}, {"sw-resize", "bottom_left_corner"}, {"w-resize", "left_side"},
    {"ew-resize", "sb_h_double_arrow"}, {"ns-resize", "sb_v_double_arrow"}, {"nesw-resize", "fd_double_arrow"},
    {"nwse-resize", "bd_double_arrow"}, {"col-resize", "split_h"}, {"row-resize", "split_v"}, {"all-scroll", "fleur"},
    {"zoom-in", "zoom_in"}, {"zoom-out", "zoom_out"},
}};

Bytes file(const Path &path, size_t limit)
{
    kdp::UniqueFd fd(open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK));
    struct stat stat{};
    if (!fd || fstat(fd.get(), &stat) < 0 || !S_ISREG(stat.st_mode) || stat.st_size <= 0 || uint64_t(stat.st_size) > limit) {
        return {};
    }
    Bytes bytes(static_cast<size_t>(stat.st_size));
    for (size_t readBytes = 0; readBytes < bytes.size();) {
        const ssize_t count = read(fd.get(), bytes.data() + readBytes, bytes.size() - readBytes);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return {};
        }
        readBytes += static_cast<size_t>(count);
    }
    return bytes;
}

bool fits(const Bytes &bytes, size_t at, size_t count)
{
    return at <= bytes.size() && count <= bytes.size() - at;
}

uint32_t word(const Bytes &bytes, size_t at)
{
    uint32_t value = 0;
    for (size_t i = 0; i < 4; ++i) {
        value |= std::to_integer<uint32_t>(bytes[at + i]) << (i * 8);
    }
    return value;
}

class CursorImage final : public Buffer
{
public:
    CursorImage(uint32_t width, uint32_t height, std::span<const std::byte> bytes)
        : m_width(width)
        , m_height(height)
        , m_bytes(bytes.begin(), bytes.end())
        , m_pixels{m_bytes, width * 4, false}
    {
    }
    uint32_t width() const override { return m_width; }
    uint32_t height() const override { return m_height; }
    const Pixels *pixels() const override { return &m_pixels; }

private:
    uint32_t m_width;
    uint32_t m_height;
    Bytes m_bytes;
    Pixels m_pixels;
};

std::string_view trimmed(std::string_view text)
{
    constexpr std::string_view space = " \t\r";
    const size_t first = text.find_first_not_of(space);
    return first == text.npos ? std::string_view{} : text.substr(first, text.find_last_not_of(space) - first + 1);
}

template<class Each>
void split(std::string_view text, std::string_view delimiters, Each each)
{
    while (!text.empty()) {
        const size_t end = std::min(text.find_first_of(delimiters), text.size());
        if (auto item = trimmed(text.substr(0, end)); !item.empty()) {
            each(item);
        }
        text.remove_prefix(std::min(end + 1, text.size()));
    }
}

bool themeName(std::string_view name)
{
    return !name.empty() && name.size() <= 255 && name != "." && name != ".." && name.find('/') == name.npos && name.find('\0') == name.npos;
}

std::vector<std::string> inherits(const Path &index)
{
    const auto bytes = file(index, maxIndex);
    if (bytes.empty()) {
        return {};
    }
    bool iconTheme = false;
    std::vector<std::string> parents;
    split({reinterpret_cast<const char *>(bytes.data()), bytes.size()}, "\n", [&](std::string_view line) {
        if (line.starts_with('[')) {
            iconTheme = line == "[Icon Theme]";
        } else if (iconTheme) {
            const auto equals = line.find('=');
            if (equals != line.npos && trimmed(line.substr(0, equals)) == "Inherits") {
                split(line.substr(equals + 1), ",; \t", [&](std::string_view parent) {
                    if (themeName(parent) && parents.size() < 64) {
                        parents.emplace_back(parent);
                    }
                });
            }
        }
    });
    return parents;
}

std::vector<CursorFrame> search(const std::vector<Path> &paths, std::string_view theme, uint32_t shape, float size,
                                std::set<std::string, std::less<>> &seen)
{
    if (!themeName(theme) || seen.size() >= 64 || !seen.emplace(theme).second) {
        return {};
    }
    std::vector<std::string> parents;
    for (const auto name : shapeNames[shape - 1]) {
        for (const auto &path : paths) {
            if (auto frames = readXcursor(path / theme / "cursors" / name, size); !frames.empty()) {
                return frames;
            }
        }
    }
    for (const auto &path : paths) {
        parents = inherits(path / theme / "index.theme");
        if (!parents.empty()) {
            break;
        }
    }
    for (const auto &parent : parents) {
        if (auto frames = search(paths, parent, shape, size, seen); !frames.empty()) {
            return frames;
        }
    }
    return {};
}
}

std::vector<CursorFrame> readXcursor(const Path &path, float size)
{
    const auto bytes = file(path, maxFile);
    if (!fits(bytes, 0, 16) || word(bytes, 0) != magic) {
        return {};
    }
    const size_t header = word(bytes, 4);
    const size_t count = word(bytes, 12);
    if (header < 16 || count > maxEntries || !fits(bytes, header, 12 * count)) {
        return {};
    }
    struct Image {
        uint32_t nominal;
        uint32_t width;
        uint32_t height;
        uint32_t xhot;
        uint32_t yhot;
        uint32_t delay;
        size_t start;
        size_t pixels;
        size_t end;
    };
    std::vector<Image> images;
    float distance = std::numeric_limits<float>::infinity();
    uint32_t nearest = 0;
    const size_t tableEnd = header + 12 * count;
    for (size_t toc = header; toc < tableEnd; toc += 12) {
        const uint32_t type = word(bytes, toc);
        const uint32_t nominal = word(bytes, toc + 4);
        const size_t start = word(bytes, toc + 8);
        if (start < tableEnd || !fits(bytes, start, 16)) {
            return {};
        }
        const size_t chunk = word(bytes, start);
        if (chunk < 16 || !fits(bytes, start, chunk) || word(bytes, start + 4) != type || word(bytes, start + 8) != nominal) {
            return {};
        }
        if (type != imageType) {
            continue;
        }
        if (!nominal || chunk < 36 || word(bytes, start + 12) != 1) {
            return {};
        }
        const uint32_t width = word(bytes, start + 16);
        const uint32_t height = word(bytes, start + 20);
        const uint32_t xhot = word(bytes, start + 24);
        const uint32_t yhot = word(bytes, start + 28);
        const size_t pixels = start + chunk;
        if (!width || !height || width > maxSide || height > maxSide || xhot >= width || yhot >= height || !fits(bytes, pixels, size_t{width} * height * 4)) {
            return {};
        }
        images.push_back({nominal, width, height, xhot, yhot, word(bytes, start + 32), start, pixels, pixels + size_t{width} * height * 4});
        if (const float away = std::abs(size - static_cast<float>(nominal)); away < distance) {
            distance = away;
            nearest = nominal;
        }
    }
    std::vector<std::pair<size_t, size_t>> ranges;
    for (const auto &image : images) {
        ranges.emplace_back(image.start, image.end);
    }
    std::ranges::sort(ranges);
    for (size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first < ranges[i - 1].second) {
            return {};
        }
    }
    std::vector<CursorFrame> frames;
    for (const auto &image : images) {
        if (image.nominal == nearest) {
            if (frames.size() == 256) {
                return {};
            }
            auto buffer = std::make_shared<CursorImage>(image.width, image.height, std::span(bytes).subspan(image.pixels, image.end - image.pixels));
            frames.push_back({std::move(buffer), {static_cast<float>(image.xhot), static_cast<float>(image.yhot)}, std::max(1u, image.delay)});
        }
    }
    return frames;
}

CursorTheme::CursorTheme(std::string theme, uint32_t size)
    : m_theme(std::move(theme))
    , m_size(size)
{
    const char *home = std::getenv("HOME");
    if (const char *path = std::getenv("XCURSOR_PATH")) {
        split(path, ":", [&](std::string_view item) {
            if (item.starts_with("~/") && home && *home) {
                m_paths.emplace_back(Path(home) / item.substr(2));
            } else if (!item.starts_with('~')) {
                m_paths.emplace_back(item);
            }
        });
    }
    if (home && *home) {
        m_paths.emplace_back(Path(home) / ".local/share/icons");
        m_paths.emplace_back(Path(home) / ".icons");
    }
    m_paths.emplace_back("/usr/share/icons");
    m_paths.emplace_back("/usr/share/pixmaps");
}

bool CursorTheme::is(const std::string &theme, uint32_t size) const
{
    return m_theme == theme && m_size == size;
}

const CursorFrame *CursorTheme::at(uint32_t shape, float scale, Nanoseconds time)
{
    if (m_shape != shape || m_scale != scale) {
        m_shape = shape;
        m_scale = scale;
        m_start = time;
        m_duration = 0;
        m_frames.clear();
        const float size = static_cast<float>(m_size) * scale;
        for (const uint32_t candidate : {shape, 1u}) {
            std::set<std::string, std::less<>> seen;
            m_frames = search(m_paths, m_theme, candidate, size, seen);
            if (m_frames.empty()) {
                m_frames = search(m_paths, "default", candidate, size, seen);
            }
            if (!m_frames.empty() || candidate == 1) {
                break;
            }
        }
        for (const auto &frame : m_frames) {
            m_duration += frame.delay * perMillisecond;
        }
    }
    if (m_frames.empty()) {
        return nullptr;
    }
    Nanoseconds elapsed = std::max<Nanoseconds>(0, time - m_start) % m_duration;
    for (const auto &frame : m_frames) {
        elapsed -= frame.delay * perMillisecond;
        if (elapsed < 0) {
            return &frame;
        }
    }
    return &m_frames.front();
}

bool CursorTheme::animated() const
{
    return m_frames.size() > 1;
}

uint32_t resizeCursorShape(uint32_t edges)
{
    switch (edges) {
    case RightEdge: return 18;
    case TopEdge: return 19;
    case TopEdge | RightEdge: return 20;
    case TopEdge | LeftEdge: return 21;
    case BottomEdge: return 22;
    case BottomEdge | RightEdge: return 23;
    case BottomEdge | LeftEdge: return 24;
    case LeftEdge: return 25;
    default: return 13;
    }
}
}
