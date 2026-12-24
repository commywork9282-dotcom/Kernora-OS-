// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "geometry.h"
#include "motion.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace kengine
{
struct CursorFrame {
    std::shared_ptr<Buffer> buffer;
    Point hot;
    uint32_t delay = 0;
    float density = 1;
};

struct CursorWish {
    std::vector<std::string> drawings;
    uint32_t size = 0;
    float scale = 1;
};

using CursorFrames = std::vector<CursorFrame>;
using CursorPictures = std::vector<CursorFrames>;
using CursorPainter = std::function<void(const CursorWish &wish, std::function<void(CursorPictures)> done)>;

struct CursorChoice {
    std::string theme;
    uint32_t size;
    bool operator==(const CursorChoice &) const = default;
};

CursorChoice chosenCursor();
CursorFrames readXcursor(const std::filesystem::path &path, float size, float scale = 1);
std::optional<CursorPictures> readDrawnCursors(std::span<const std::byte> bytes, size_t drawings, float scale);

class CursorTheme
{
public:
    CursorTheme(std::string theme, uint32_t size);
    bool is(const std::string &theme, uint32_t size) const;
    std::optional<CursorWish> wish(float scale, uint32_t shape = 0);
    void take(const CursorWish &wish, CursorPictures pictures);
    const CursorFrame *at(uint32_t shape, float scale, Nanoseconds time);
    bool animated() const;

private:
    struct Entry {
        std::string drawing;
        std::filesystem::path picture;
    };

    void discover(const std::string &theme);
    const Entry *find(std::string_view name) const;
    CursorFrames load(uint32_t shape, float scale) const;

    std::map<std::string, Entry, std::less<>> m_entries;
    std::map<std::pair<std::string, float>, CursorFrames> m_drawn;
    std::vector<float> m_asked;
    std::string m_theme;
    uint32_t m_size;
    uint32_t m_usedSize;
    uint32_t m_shape = 0;
    float m_scale = 0;
    Nanoseconds m_start = 0;
    Nanoseconds m_duration = 0;
    CursorFrames m_frames;
};

inline constexpr uint32_t lastCursorShape = 34;
inline constexpr uint32_t pirateCursor = 35;
inline constexpr uint32_t cursorShapes = 35;
uint32_t resizeCursorShape(uint32_t edges);
}
