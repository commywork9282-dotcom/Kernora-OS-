// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../motion.h"
#include "../scene.h"

#include <vector>

namespace kengine::effects
{
inline constexpr float mostZoom = 10000;

enum class Follow : uint32_t {
    Cursor,
    Middle,
    Edges,
    Nothing,
};

struct Magnification {
    float zoom = 1;
    Nanoseconds duration = 0;
    Follow follow = Follow::Cursor;
    LensPointer pointer = LensPointer::Grown;
    float grid = 15;
};

class Magnifier
{
public:
    void set(const Magnification &wish, Point cursor, Nanoseconds now);
    void pan(Point share, const std::vector<Rect> &screens, Nanoseconds now);
    void cursorMoved(Point cursor);
    bool step(Nanoseconds now, const std::vector<Rect> &screens);
    bool on() const;
    float zoom() const;
    View room(const View &view, const std::vector<Rect> &screens) const;
    Lens through(const View &view, const View &room) const;

private:
    struct Pan {
        Point by;
        Nanoseconds start = 0;
        int done = 0;
    };

    void aim(const std::vector<Rect> &screens);

    Magnification m_wish;
    double m_zoom = 1;
    double m_from = 1;
    Nanoseconds m_start = 0;
    Nanoseconds m_last = 0;
    Point m_pointer;
    Point m_cursor;
    Point m_held;
    Point m_shift;
    std::optional<Pan> m_pan;
};
}
