// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "xcursor.h"

#include "server/popup.h"
#include "settings.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <cstring>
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
constexpr uint32_t maxDrawnSide = 2048;
constexpr uint32_t maxEntries = 4096;
constexpr uint32_t maxFrames = 256;
constexpr uint32_t usualSize = 24;
constexpr size_t maxThemes = 64;
constexpr size_t mostScales = 8;
constexpr size_t maxFile = 32 << 20;
constexpr size_t maxIndex = 64 << 10;
constexpr Nanoseconds perMillisecond = 1000000;

const std::array<std::vector<const char *>, cursorShapes> shapeNames{{
    {"default", "left_ptr", "arrow", "dnd-none", "op_left_arrow"},
    {"context-menu"},
    {"help", "whats_this", "d9ce0ab605698f320427677b458ad60b", "left_ptr_help", "question_arrow", "dnd-ask", "5c6cd98b3f3ebcb1f9c7f1c204630408"},
    {"pointer", "pointing_hand", "hand2", "hand", "hand1", "e29285e634086352946a0e7090d73106", "9d800788f1b08800ae810202380a0822"},
    {"progress", "left_ptr_watch", "3ecb610c1bf2410f44200f48c40d3599", "00000000000000020006000e7e9ffc3f", "08e8e1c95fe2fc01f976f1e063a24ccd"},
    {"wait", "watch", "progress"},
    {"cell", "plus"},
    {"crosshair", "cross", "diamond-cross", "cross-reverse"},
    {"text", "ibeam", "xterm"},
    {"vertical-text", "xterm"},
    {"alias", "link", "dnd-link", "3085a0e285430894940527032f8b26df", "640fb0e74195791501fd1ed57b41487f", "a2a266d0498c3104214a47bd64ab0fc8"},
    {"copy", "dnd-copy", "1081e37283d90000800003c07f3ef6bf", "6407b0e94181790501fd1e167b474872", "b66166c04f8c3109214a4fbd64a50fc8"},
    {"move", "dnd-move", "fleur"},
    {"no-drop", "dnd-none"},
    {"not-allowed", "forbidden", "03b6e0fcb3499374a867c041f52298f0", "circle", "dnd-no-drop", "crossed_circle"},
    {"grab", "openhand", "9141b49c8149039304290b508d208c40", "all_scroll", "all-scroll"},
    {"grabbing", "closedhand", "05e88622050804100c20044008402080", "4498f0e0c1937ffe01fd06f973665830", "9081237383d90e509aa00f00170e968f", "fcf21c00b30f7e3f83fe0dfd12e71cff", "fleur"},
    {"e-resize", "size_hor", "028006030e0e7ebffc7f7070c0600140", "sb_h_double_arrow", "h_double_arrow", "row-resize", "left_side", "right_side"},
    {"n-resize", "size_ver", "00008160000006810000408080010102", "sb_v_double_arrow", "v_double_arrow", "col-resize", "top_side"},
    {"ne-resize", "size_bdiag", "fcf1c3c7cd4491d801f1e1c78f100000", "fd_double_arrow", "top_right_corner"},
    {"nw-resize", "size_fdiag", "c7088f0f3e6c8088236ef8e1e3e70000", "bd_double_arrow", "top_left_corner"},
    {"s-resize", "size_ver", "00008160000006810000408080010102", "sb_v_double_arrow", "v_double_arrow", "col-resize", "bottom_side"},
    {"se-resize", "size_fdiag", "c7088f0f3e6c8088236ef8e1e3e70000", "bd_double_arrow", "bottom_right_corner"},
    {"sw-resize", "size_bdiag", "fcf1c3c7cd4491d801f1e1c78f100000", "fd_double_arrow", "bottom_left_corner"},
    {"w-resize", "size_hor", "028006030e0e7ebffc7f7070c0600140", "sb_h_double_arrow", "h_double_arrow", "right_side", "left_side"},
    {"ew-resize", "size_hor", "028006030e0e7ebffc7f7070c0600140", "sb_h_double_arrow", "h_double_arrow", "e-resize", "w-resize", "row-resize", "right_side", "left_side"},
    {"ns-resize", "size_ver", "00008160000006810000408080010102", "sb_v_double_arrow", "v_double_arrow", "n-resize", "s-resize", "col-resize", "top_side", "bottom_side",
     "base_arrow_up", "base_arrow_down", "based_arrow_down", "based_arrow_up"},
    {"nesw-resize", "size_bdiag", "fcf1c3c7cd4491d801f1e1c78f100000", "fd_double_arrow", "bottom_left_corner", "top_right_corner"},
    {"nwse-resize", "size_fdiag", "c7088f0f3e6c8088236ef8e1e3e70000", "bd_double_arrow", "bottom_right_corner", "top_left_corner"},
    {"col-resize", "split_h", "14fef782d02440884392942c11205230", "size_hor"},
    {"row-resize", "split_v", "2870a09082c103050810ffdffffe0204", "size_ver"},
    {"all-scroll", "size_all", "fleur"},
    {"zoom-in", "zoom_in"},
    {"zoom-out", "zoom_out"},
    {"pirate"},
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

std::vector<Path> placesOfThemes()
{
    std::vector<Path> places;
    const char *home = std::getenv("HOME");
    const auto add = [&](const char *variable, std::string_view otherwise, const Path &below) {
        const char *value = std::getenv(variable);
        split(value && *value ? std::string_view(value) : otherwise, ":", [&](std::string_view item) {
            if (item.starts_with('~')) {
                if (home && *home && (item.size() == 1 || item[1] == '/')) {
                    places.push_back(Path(home) / item.substr(std::min<size_t>(item.size(), 2)) / below);
                }
            } else {
                places.push_back(Path(item) / below);
            }
        });
    };
    if (const char *path = std::getenv("XCURSOR_PATH"); path && *path) {
        add("XCURSOR_PATH", {}, {});
        return places;
    }
    if (home && *home) {
        places.emplace_back(Path(home) / ".icons");
    }
    add("XDG_DATA_HOME", "~/.local/share", "icons");
    add("XDG_DATA_DIRS", "/usr/local/share:/usr/share", "icons");
    return places;
}

template<class Each>
void namesIn(const Path &folder, bool folders, Each each)
{
    std::error_code problem;
    uint32_t count = 0;
    for (std::filesystem::directory_iterator item(folder, problem), end; !problem && item != end && count < maxEntries; item.increment(problem), ++count) {
        std::error_code unknown;
        if (folders ? item->is_directory(unknown) : item->is_regular_file(unknown)) {
            each(item->path().filename().string(), item->path());
        }
    }
}
}

CursorChoice chosenCursor()
{
    const auto said = [](const char *name) {
        const char *value = std::getenv(name);
        return std::string_view(value ? value : "");
    };
    const auto settings = Settings::read(Settings::places("kcminputrc"));
    const std::string_view theme = said("XCURSOR_THEME");
    const std::string_view text = said("XCURSOR_SIZE");
    uint32_t size = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), size);
    if (error != std::errc{} || end != text.data() + text.size() || !size || size > maxSide) {
        size = usualSize;
    }
    return {settings.text("Mouse", "cursorTheme", theme.empty() ? "breeze_cursors" : theme),
            static_cast<uint32_t>(std::clamp(settings.number("Mouse", "cursorSize", size), 1.0, double{maxSide}))};
}

CursorFrames readXcursor(const Path &path, float size, float scale)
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
    constexpr float hair = 1e-3f;
    const float wanted = std::floor(size * scale + hair);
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
        if (const float away = std::abs(wanted - static_cast<float>(nominal)); away < distance) {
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
    CursorFrames frames;
    for (const auto &image : images) {
        if (image.nominal == nearest) {
            if (frames.size() == maxFrames) {
                return {};
            }
            auto buffer = std::make_shared<CursorImage>(image.width, image.height, std::span(bytes).subspan(image.pixels, image.end - image.pixels));
            const float density = std::max(1.0f, static_cast<float>(image.nominal) / size);
            frames.push_back({std::move(buffer), {static_cast<float>(image.xhot) / density, static_cast<float>(image.yhot) / density}, std::max(1u, image.delay), density});
        }
    }
    return frames;
}

std::optional<CursorPictures> readDrawnCursors(std::span<const std::byte> bytes, size_t drawings, float scale)
{
    size_t at = 0;
    const auto next = [&](auto &value) {
        if (bytes.size() - at < sizeof(value)) {
            return false;
        }
        std::memcpy(&value, bytes.data() + at, sizeof(value));
        at += sizeof(value);
        return true;
    };
    CursorPictures pictures;
    for (size_t i = 0; i < drawings; ++i) {
        uint32_t count = 0;
        if (!next(count) || count > maxFrames) {
            return std::nullopt;
        }
        CursorFrames &frames = pictures.emplace_back();
        for (uint32_t j = 0; j < count; ++j) {
            uint32_t width = 0;
            uint32_t height = 0;
            CursorFrame frame;
            if (!next(width) || !next(height) || !next(frame.hot.x) || !next(frame.hot.y) || !next(frame.delay) || !width || !height || width > maxDrawnSide || height > maxDrawnSide
                || !(std::abs(frame.hot.x) <= maxSide) || !(std::abs(frame.hot.y) <= maxSide) || bytes.size() - at < size_t{width} * height * 4) {
                return std::nullopt;
            }
            frame.delay = std::max(1u, frame.delay);
            frame.density = scale;
            frame.buffer = std::make_shared<CursorImage>(width, height, bytes.subspan(at, size_t{width} * height * 4));
            at += size_t{width} * height * 4;
            frames.push_back(std::move(frame));
        }
    }
    return at == bytes.size() ? std::optional(std::move(pictures)) : std::nullopt;
}

CursorTheme::CursorTheme(std::string theme, uint32_t size)
    : m_theme(std::move(theme))
    , m_size(size)
    , m_usedSize(size)
{
    discover(m_theme);
    for (const char *other : {"default", "breeze_cursors"}) {
        if (m_entries.empty()) {
            m_usedSize = usualSize;
            discover(other);
        }
    }
}

void CursorTheme::discover(const std::string &theme)
{
    const std::vector<Path> places = placesOfThemes();
    std::vector<std::string> waiting{theme};
    std::set<std::string, std::less<>> seen;
    while (!waiting.empty() && seen.size() < maxThemes) {
        const std::string name = std::move(waiting.back());
        waiting.pop_back();
        if (!themeName(name) || !seen.insert(name).second) {
            continue;
        }
        std::vector<std::string> parents;
        for (const Path &place : places) {
            const Path folder = place / name;
            std::error_code unknown;
            const Path drawings = folder / "cursors_scalable";
            const Path pictures = folder / "cursors";
            if (std::filesystem::is_directory(drawings, unknown)) {
                namesIn(drawings, true, [&](std::string shape, const Path &path) {
                    const Path whole = std::filesystem::canonical(path, unknown);
                    m_entries.try_emplace(std::move(shape), Entry{unknown ? path.string() : whole.string(), pictures / path.filename()});
                });
            } else {
                namesIn(pictures, false, [&](std::string shape, const Path &path) {
                    m_entries.try_emplace(std::move(shape), Entry{{}, path});
                });
            }
            if (parents.empty()) {
                parents = inherits(folder / "index.theme");
            }
        }
        waiting.insert(waiting.end(), parents.rbegin(), parents.rend());
    }
}

const CursorTheme::Entry *CursorTheme::find(std::string_view name) const
{
    const auto at = m_entries.find(name);
    return at == m_entries.end() ? nullptr : &at->second;
}

bool CursorTheme::is(const std::string &theme, uint32_t size) const
{
    return m_theme == theme && m_size == size;
}

std::optional<CursorWish> CursorTheme::wish(float scale, uint32_t shape)
{
    if (std::ranges::find(m_asked, scale) != m_asked.end()) {
        return std::nullopt;
    }
    if (m_asked.size() == mostScales) {
        std::erase_if(m_drawn, [this](const auto &drawn) {
            return drawn.first.second == m_asked.front();
        });
        m_asked.erase(m_asked.begin());
    }
    m_asked.push_back(scale);
    std::set<std::string> drawings;
    for (const auto &names : shape ? std::span(shapeNames).subspan(shape - 1, 1) : std::span(shapeNames)) {
        for (const char *name : names) {
            if (const Entry *entry = find(name)) {
                if (!entry->drawing.empty()) {
                    drawings.insert(entry->drawing);
                }
                break;
            }
        }
    }
    if (drawings.empty()) {
        return std::nullopt;
    }
    return CursorWish{{drawings.begin(), drawings.end()}, m_usedSize, scale};
}

void CursorTheme::take(const CursorWish &wish, CursorPictures pictures)
{
    if (wish.size != m_usedSize || std::ranges::find(m_asked, wish.scale) == m_asked.end()) {
        return;
    }
    for (size_t i = 0; i < std::min(pictures.size(), wish.drawings.size()); ++i) {
        m_drawn.insert_or_assign({wish.drawings[i], wish.scale}, std::move(pictures[i]));
    }
    m_shape = 0;
}

CursorFrames CursorTheme::load(uint32_t shape, float scale) const
{
    for (const char *name : shapeNames[shape - 1]) {
        const Entry *entry = find(name);
        if (!entry) {
            continue;
        }
        if (const auto drawn = m_drawn.find({entry->drawing, scale}); drawn != m_drawn.end() && !drawn->second.empty()) {
            return drawn->second;
        }
        if (auto frames = readXcursor(entry->picture, static_cast<float>(m_usedSize), scale); !frames.empty()) {
            return frames;
        }
    }
    return {};
}

const CursorFrame *CursorTheme::at(uint32_t shape, float scale, Nanoseconds time)
{
    if (m_shape != shape || m_scale != scale) {
        m_shape = shape;
        m_scale = scale;
        m_start = time;
        m_duration = 0;
        m_frames = load(shape, scale);
        if (m_frames.empty() && shape != 1) {
            m_frames = load(1, scale);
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
    default: return 17;
    }
}
}
