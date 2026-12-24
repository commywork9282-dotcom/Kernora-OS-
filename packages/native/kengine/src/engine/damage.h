// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lights.h"
#include "region.h"
#include "scene.h"

#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace kengine
{
struct Sheet {
    int width = 0;
    int height = 0;
    Color background;
    Gains gains{1, 1, 1};

    bool operator==(const Sheet &) const = default;
};

class Damage
{
public:
    Region next(const Frame &frame, const Sheet &sheet, int age);
    void lose();
    bool quiet() const;
    void skip();
    bool still(const Frame &frame, const Sheet &sheet) const;

private:
    struct Mark {
        Item item;
        std::weak_ptr<Buffer> buffer;
        uint64_t revision = 0;
        int clip = -1;
        int body = -1;
        Box box;
    };
    struct Print {
        std::vector<Mark> marks;
        std::vector<Clip> clips;
        std::vector<Body> bodies;
        Sheet sheet;
        float scale = 1;
        bool special = false;
    };

    static Print printOf(const Frame &frame, const Sheet &sheet);
    static bool alike(const Print &old, const Mark &before, const Print &now, const Mark &after);
    static Region between(const Print &old, const Print &now, const Frame &frame);

    std::optional<Print> m_last;
    std::deque<Region> m_past;
};
}
