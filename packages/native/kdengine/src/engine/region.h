// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

namespace kdengine
{
struct Box {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool operator==(const Box &) const = default;
    bool empty() const;
};

class Region
{
public:
    Region() = default;
    Region(const Box &box);
    void add(const Box &box);
    void add(const Region &other);
    void take(const Box &box);
    void take(const Region &other);
    void clip(const Box &box);
    void clip(const Region &other);
    void move(int x, int y);
    void clear();
    bool empty() const;
    bool contains(int x, int y) const;
    bool covers(const Box &box) const;
    Box bounds() const;
    long long area() const;
    const std::vector<Box> &boxes() const;

private:
    void set(const std::vector<Box> &boxes);

    std::vector<Box> m_boxes;
};
}
