// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "region.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <utility>

namespace kdengine
{
namespace
{
int clampToInt(long long value)
{
    if (value < INT_MIN) {
        return INT_MIN;
    }
    if (value > INT_MAX) {
        return INT_MAX;
    }
    return static_cast<int>(value);
}

std::vector<Box> subtract(const Box &first, const Box &second)
{
    const Box overlap{std::max(first.left, second.left), std::max(first.top, second.top), std::min(first.right, second.right), std::min(first.bottom, second.bottom)};
    if (overlap.empty()) {
        return {first};
    }
    std::vector<Box> parts;
    if (first.top < overlap.top) {
        parts.push_back({first.left, first.top, first.right, overlap.top});
    }
    if (overlap.bottom < first.bottom) {
        parts.push_back({first.left, overlap.bottom, first.right, first.bottom});
    }
    if (first.left < overlap.left) {
        parts.push_back({first.left, overlap.top, overlap.left, overlap.bottom});
    }
    if (overlap.right < first.right) {
        parts.push_back({overlap.right, overlap.top, first.right, overlap.bottom});
    }
    return parts;
}

std::vector<Box> difference(const std::vector<Box> &base, const std::vector<Box> &cut)
{
    std::vector<Box> current = base;
    for (const Box &box : cut) {
        if (box.empty()) {
            continue;
        }
        std::vector<Box> next;
        for (const Box &piece : current) {
            const std::vector<Box> parts = subtract(piece, box);
            next.insert(next.end(), parts.begin(), parts.end());
        }
        current = std::move(next);
        if (current.empty()) {
            break;
        }
    }
    return current;
}

void appendIntersections(std::vector<Box> &into, const std::vector<Box> &first, const std::vector<Box> &second)
{
    for (const Box &a : first) {
        for (const Box &b : second) {
            const Box overlap{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
            if (!overlap.empty()) {
                into.push_back(overlap);
            }
        }
    }
}

std::vector<std::pair<int, int>> spansAt(const std::vector<Box> &boxes, int start, int stop)
{
    std::vector<std::pair<int, int>> spans;
    for (const Box &box : boxes) {
        if (!box.empty() && box.top <= start && box.bottom >= stop) {
            spans.push_back({box.left, box.right});
        }
    }
    std::sort(spans.begin(), spans.end());
    std::vector<std::pair<int, int>> merged;
    for (const auto &span : spans) {
        if (!merged.empty() && span.first <= merged.back().second) {
            merged.back().second = std::max(merged.back().second, span.second);
        } else {
            merged.push_back(span);
        }
    }
    return merged;
}

std::vector<Box> build(const std::vector<Box> &boxes)
{
    std::vector<int> edges;
    for (const Box &box : boxes) {
        if (!box.empty()) {
            edges.push_back(box.top);
            edges.push_back(box.bottom);
        }
    }
    std::sort(edges.begin(), edges.end());
    edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
    std::vector<Box> result;
    std::vector<std::pair<int, int>> above;
    for (std::size_t edge = 0; edge + 1 < edges.size(); ++edge) {
        std::vector<std::pair<int, int>> spans = spansAt(boxes, edges[edge], edges[edge + 1]);
        if (!spans.empty() && spans == above) {
            for (std::size_t index = result.size() - spans.size(); index < result.size(); ++index) {
                result[index].bottom = edges[edge + 1];
            }
        } else {
            for (const auto &[left, right] : spans) {
                result.push_back({left, edges[edge], right, edges[edge + 1]});
            }
        }
        above = std::move(spans);
    }
    return result;
}
}

bool Box::empty() const
{
    return right <= left || bottom <= top;
}

Region::Region(const Box &box)
{
    add(box);
}

void Region::set(const std::vector<Box> &boxes)
{
    m_boxes = build(boxes);
}

void Region::add(const Box &box)
{
    if (box.empty()) {
        return;
    }
    std::vector<Box> all = m_boxes;
    all.push_back(box);
    set(all);
}

void Region::add(const Region &other)
{
    std::vector<Box> all = m_boxes;
    all.insert(all.end(), other.m_boxes.begin(), other.m_boxes.end());
    set(all);
}

void Region::take(const Box &box)
{
    if (box.empty() || m_boxes.empty()) {
        return;
    }
    set(difference(m_boxes, {box}));
}

void Region::take(const Region &other)
{
    if (other.m_boxes.empty() || m_boxes.empty()) {
        return;
    }
    set(difference(m_boxes, other.m_boxes));
}

void Region::clip(const Box &box)
{
    if (box.empty() || m_boxes.empty()) {
        clear();
        return;
    }
    std::vector<Box> next;
    appendIntersections(next, m_boxes, {box});
    set(next);
}

void Region::clip(const Region &other)
{
    if (other.m_boxes.empty() || m_boxes.empty()) {
        clear();
        return;
    }
    std::vector<Box> next;
    appendIntersections(next, m_boxes, other.m_boxes);
    set(next);
}

void Region::move(int x, int y)
{
    if (m_boxes.empty() || (x == 0 && y == 0)) {
        return;
    }
    const long long dx = x;
    const long long dy = y;
    bool clamp = false;
    for (const Box &box : m_boxes) {
        const long long newLeft = static_cast<long long>(box.left) + dx;
        const long long newTop = static_cast<long long>(box.top) + dy;
        const long long newRight = static_cast<long long>(box.right) + dx;
        const long long newBottom = static_cast<long long>(box.bottom) + dy;
        if (newLeft < INT_MIN || newRight > INT_MAX || newTop < INT_MIN || newBottom > INT_MAX) {
            clamp = true;
            break;
        }
    }
    if (!clamp) {
        const int stepX = x;
        const int stepY = y;
        for (Box &box : m_boxes) {
            box.left += stepX;
            box.top += stepY;
            box.right += stepX;
            box.bottom += stepY;
        }
        return;
    }
    std::vector<Box> shifted;
    shifted.reserve(m_boxes.size());
    for (const Box &box : m_boxes) {
        const Box moved{clampToInt(static_cast<long long>(box.left) + dx), clampToInt(static_cast<long long>(box.top) + dy), clampToInt(static_cast<long long>(box.right) + dx), clampToInt(static_cast<long long>(box.bottom) + dy)};
        if (!moved.empty()) {
            shifted.push_back(moved);
        }
    }
    set(shifted);
}

void Region::clear()
{
    m_boxes.clear();
}

bool Region::empty() const
{
    return m_boxes.empty();
}

bool Region::contains(int x, int y) const
{
    for (const Box &box : m_boxes) {
        if (box.top > y) {
            return false;
        }
        if (box.bottom <= y) {
            continue;
        }
        if (box.left <= x && x < box.right) {
            return true;
        }
    }
    return false;
}

bool Region::covers(const Box &box) const
{
    if (box.empty()) {
        return true;
    }
    for (const Box &piece : m_boxes) {
        if (piece.left <= box.left && piece.top <= box.top && piece.right >= box.right && piece.bottom >= box.bottom) {
            return true;
        }
    }
    return difference({box}, m_boxes).empty();
}

Box Region::bounds() const
{
    if (m_boxes.empty()) {
        return {};
    }
    Box result = m_boxes.front();
    for (const Box &box : m_boxes) {
        result.left = std::min(result.left, box.left);
        result.top = std::min(result.top, box.top);
        result.right = std::max(result.right, box.right);
        result.bottom = std::max(result.bottom, box.bottom);
    }
    return result;
}

long long Region::area() const
{
    long long total = 0;
    for (const Box &box : m_boxes) {
        total += (static_cast<long long>(box.right) - box.left) * (static_cast<long long>(box.bottom) - box.top);
    }
    return total;
}

const std::vector<Box> &Region::boxes() const
{
    return m_boxes;
}
}
