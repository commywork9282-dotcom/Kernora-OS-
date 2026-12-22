// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../motion.h"
#include "cursor.h"

#include <filesystem>
#include <string>
#include <vector>

namespace kengine
{
struct CursorFrame {
    std::shared_ptr<Buffer> buffer;
    Point hot;
    uint32_t delay = 0;
};

std::vector<CursorFrame> readXcursor(const std::filesystem::path &path, float size);

class CursorTheme
{
public:
    CursorTheme(std::string theme, uint32_t size);
    bool is(const std::string &theme, uint32_t size) const;
    const CursorFrame *at(uint32_t shape, float scale, Nanoseconds time);
    bool animated() const;

private:
    std::vector<std::filesystem::path> m_paths;
    std::string m_theme;
    uint32_t m_size;
    uint32_t m_shape = 0;
    float m_scale = 0;
    Nanoseconds m_start = 0;
    Nanoseconds m_duration = 0;
    std::vector<CursorFrame> m_frames;
};

inline constexpr uint32_t lastCursorShape = 34;
uint32_t resizeCursorShape(uint32_t edges);
}
