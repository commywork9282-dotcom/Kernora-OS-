// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
struct Box {
    int64_t left = 0;
    int64_t top = 0;
    int64_t right = 0;
    int64_t bottom = 0;

    static Box of(int32_t x, int32_t y, int32_t width, int32_t height);
    bool empty() const;
    int64_t width() const;
    int64_t height() const;
    Box cut(const Box &other) const;
    Box joined(const Box &other) const;
    bool operator==(const Box &) const = default;
};

class Region
{
public:
    explicit Region(wl_resource *resource);
    static void create(wl_client *client, wl_resource *resource, uint32_t id);
    void add(int32_t x, int32_t y, int32_t width, int32_t height);
    void subtract(int32_t x, int32_t y, int32_t width, int32_t height);
    Box bounds() const;
    const std::vector<Box> &boxes() const;

private:
    wl_resource *m_resource;
    std::vector<Box> m_boxes;
};
}
