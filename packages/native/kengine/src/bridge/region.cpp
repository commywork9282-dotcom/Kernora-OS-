// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "region.h"

#include "resource.h"

#include <algorithm>

namespace bridge
{
namespace
{
constexpr size_t mostBoxes = 1024;

const struct wl_region_interface regionCalls = {
    .destroy = letGo,
    .add = on<&Region::add>,
    .subtract = on<&Region::subtract>,
};
}

Box Box::of(int32_t x, int32_t y, int32_t width, int32_t height)
{
    return {x, y, int64_t{x} + std::max(width, 0), int64_t{y} + std::max(height, 0)};
}

bool Box::empty() const
{
    return right <= left || bottom <= top;
}

int64_t Box::width() const
{
    return right - left;
}

int64_t Box::height() const
{
    return bottom - top;
}

Box Box::cut(const Box &other) const
{
    const Box shared{std::max(left, other.left), std::max(top, other.top), std::min(right, other.right), std::min(bottom, other.bottom)};
    return shared.empty() ? Box{} : shared;
}

Box Box::joined(const Box &other) const
{
    if (empty()) {
        return other;
    }
    if (other.empty()) {
        return *this;
    }
    return {std::min(left, other.left), std::min(top, other.top), std::max(right, other.right), std::max(bottom, other.bottom)};
}

Region::Region(wl_resource *resource)
    : m_resource(resource)
{
}

void Region::create(wl_client *client, wl_resource *resource, uint32_t id)
{
    make<Region>(client, wl_region_interface, &regionCalls, wl_resource_get_version(resource), id);
}

void Region::add(int32_t x, int32_t y, int32_t width, int32_t height)
{
    const Box box = Box::of(x, y, width, height);
    if (box.empty()) {
        return;
    }
    if (std::ranges::any_of(m_boxes, [&](const Box &other) {
            return !other.cut(box).empty();
        })) {
        subtract(x, y, width, height);
    }
    if (m_boxes.size() >= mostBoxes) {
        wl_resource_post_no_memory(m_resource);
        return;
    }
    m_boxes.push_back(box);
}

void Region::subtract(int32_t x, int32_t y, int32_t width, int32_t height)
{
    const Box hole = Box::of(x, y, width, height);
    if (hole.empty()) {
        return;
    }
    std::vector<Box> left;
    for (const Box &box : m_boxes) {
        const Box shared = box.cut(hole);
        if (shared.empty()) {
            left.push_back(box);
            continue;
        }
        for (const Box &piece : {Box{box.left, box.top, box.right, shared.top}, Box{box.left, shared.bottom, box.right, box.bottom},
                                 Box{box.left, shared.top, shared.left, shared.bottom}, Box{shared.right, shared.top, box.right, shared.bottom}}) {
            if (!piece.empty()) {
                left.push_back(piece);
            }
        }
    }
    if (left.size() > mostBoxes) {
        wl_resource_post_no_memory(m_resource);
        return;
    }
    m_boxes = std::move(left);
}

const std::vector<Box> &Region::boxes() const
{
    return m_boxes;
}

Box Region::bounds() const
{
    Box all;
    for (const Box &box : m_boxes) {
        all = all.joined(box);
    }
    return all;
}
}
