// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "damage.h"

#include "render/glass.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace kengine
{
namespace
{
constexpr size_t longest = 4;
constexpr size_t mostBoxes = 16;
constexpr size_t mostParts = 8;

Box boxOf(const Rect &rect)
{
    return {static_cast<int>(std::floor(rect.x)), static_cast<int>(std::floor(rect.y)), static_cast<int>(std::ceil(rect.right())), static_cast<int>(std::ceil(rect.bottom()))};
}

bool sameClips(const std::vector<Clip> &old, int before, const std::vector<Clip> &now, int after)
{
    while (before >= 0 && after >= 0) {
        const Clip &a = old[before];
        const Clip &b = now[after];
        if (a.rect != b.rect || a.corners != b.corners) {
            return false;
        }
        before = a.outer;
        after = b.outer;
    }
    return before < 0 && after < 0;
}

Box joint(const Box &one, const Box &other)
{
    return {std::max(one.left, other.left), std::max(one.top, other.top), std::min(one.right, other.right), std::min(one.bottom, other.bottom)};
}

const Region *partsSince(const Item &item, const std::weak_ptr<Buffer> &before, uint64_t revision)
{
    if (!item.buffer || item.part.width <= 0 || item.part.height <= 0) {
        return nullptr;
    }
    const auto step = std::ranges::find_if(item.buffer->steps(), [&](const Buffer::Step &entry) {
        return entry.revision == revision && sameOwner(entry.from, before);
    });
    return step == item.buffer->steps().end() ? nullptr : &step->parts;
}

void addParts(Region &region, const Item &item, const Region &parts, const Box &within)
{
    const auto width = static_cast<float>(item.buffer->width());
    const auto height = static_cast<float>(item.buffer->height());
    const float across = item.rect.width / (item.part.width * width);
    const float along = item.rect.height / (item.part.height * height);
    const float left = item.rect.x - item.part.x * width * across;
    const float top = item.rect.y - item.part.y * height * along;
    const auto add = [&](const Box &part) {
        const Rect shown{left + static_cast<float>(part.left - 1) * across - 1, top + static_cast<float>(part.top - 1) * along - 1,
                         static_cast<float>(part.right - part.left + 2) * across + 2, static_cast<float>(part.bottom - part.top + 2) * along + 2};
        const Rect limit{static_cast<float>(within.left), static_cast<float>(within.top), static_cast<float>(within.right - within.left),
                         static_cast<float>(within.bottom - within.top)};
        region.add(boxOf(shown.intersected(limit)));
    };
    if (parts.boxes().size() > mostParts) {
        add(parts.bounds());
        return;
    }
    for (const Box &part : parts.boxes()) {
        add(part);
    }
}

bool touches(const Region &region, const Box &box)
{
    return std::ranges::any_of(region.boxes(), [&box](const Box &piece) {
        return !joint(piece, box).empty();
    });
}

std::vector<Box> glassesOf(const Frame &frame, const Sheet &sheet)
{
    std::vector<Box> glasses;
    const auto width = static_cast<float>(sheet.width);
    const auto height = static_cast<float>(sheet.height);
    for (const Item &item : frame.items) {
        if (item.blur <= 0 || frame.seen(item, width, height).empty()) {
            continue;
        }
        const Kawase kawase(item.blur);
        if (kawase.passes > 0) {
            glasses.push_back(boxOf(behindGlass(item, kawase, frame.scale, width, height)));
        }
    }
    return glasses;
}

void spread(Region &region, const std::vector<Box> &glasses)
{
    for (;;) {
        if (region.boxes().size() > mostBoxes) {
            region = Region(region.bounds());
        }
        const auto glass = std::ranges::find_if(glasses, [&region](const Box &box) {
            return touches(region, box) && !region.covers(box);
        });
        if (glass == glasses.end()) {
            return;
        }
        region.add(*glass);
    }
}
}

Damage::Print Damage::printOf(const Frame &frame, const Sheet &sheet)
{
    Print print;
    print.sheet = sheet;
    print.scale = frame.scale;
    print.special = !frame.groups.empty() || frame.wave || !frame.tone.plain() || !frame.lens.plain();
    print.clips = frame.clips;
    print.bodies = frame.bodies;
    print.marks.reserve(frame.items.size());
    for (const Item &item : frame.items) {
        Mark &mark = print.marks.emplace_back();
        mark.item = item;
        if (item.buffer) {
            mark.buffer = item.buffer;
            mark.revision = item.buffer->revision();
            mark.item.buffer.reset();
        }
        mark.clip = std::exchange(mark.item.clip, -1);
        mark.body = std::exchange(mark.item.body, -1);
        mark.item.group = -1;
        mark.box = boxOf(frame.seen(item, static_cast<float>(sheet.width), static_cast<float>(sheet.height)));
    }
    return print;
}

bool Damage::alike(const Print &old, const Mark &before, const Print &now, const Mark &after)
{
    if (!(before.item == after.item) || (before.body < 0) != (after.body < 0) || (before.body >= 0 && old.bodies[before.body] != now.bodies[after.body])) {
        return false;
    }
    return sameClips(old.clips, before.clip, now.clips, after.clip);
}

Region Damage::between(const Print &old, const Print &now, const Frame &frame)
{
    if (old.special || now.special || old.sheet != now.sheet || old.scale != now.scale) {
        return Box{0, 0, now.sheet.width, now.sheet.height};
    }
    std::unordered_map<LayerId, std::vector<size_t>> places;
    for (size_t at = old.marks.size(); at-- > 0;) {
        places[old.marks[at].item.layer].push_back(at);
    }
    Region region;
    std::vector<bool> met(old.marks.size());
    size_t next = 0;
    for (size_t order = 0; order < now.marks.size(); ++order) {
        const Mark &mark = now.marks[order];
        const auto found = places.find(mark.item.layer);
        if (found == places.end() || found->second.empty()) {
            region.add(mark.box);
            continue;
        }
        const size_t at = found->second.back();
        found->second.pop_back();
        met[at] = true;
        const Mark &before = old.marks[at];
        const bool below = at < next;
        next = std::max(next, at + 1);
        if (below || !alike(old, before, now, mark)) {
            region.add(before.box);
            region.add(mark.box);
        } else if (!sameOwner(before.buffer, mark.buffer)) {
            if (const Region *parts = partsSince(frame.items[order], before.buffer, before.revision)) {
                addParts(region, frame.items[order], *parts, mark.box);
            } else {
                region.add(mark.box);
            }
        } else if (before.revision != mark.revision) {
            region.add(mark.box);
        }
    }
    for (size_t at = 0; at < met.size(); ++at) {
        if (!met[at]) {
            region.add(old.marks[at].box);
        }
    }
    return region;
}

Region Damage::next(const Frame &frame, const Sheet &sheet, int age)
{
    const Box whole{0, 0, sheet.width, sheet.height};
    Print print = printOf(frame, sheet);
    m_past.push_front(m_last ? between(*m_last, print, frame) : Region(whole));
    m_last = std::move(print);
    if (m_past.size() > longest) {
        m_past.pop_back();
    }
    if (age < 1 || static_cast<size_t>(age) > m_past.size()) {
        return whole;
    }
    Region region;
    for (int back = 0; back < age; ++back) {
        region.add(m_past[back]);
    }
    spread(region, glassesOf(frame, sheet));
    return region;
}

bool Damage::quiet() const
{
    return !m_past.empty() && m_past.front().empty();
}

void Damage::skip()
{
    m_past.pop_front();
}

bool Damage::still(const Frame &frame, const Sheet &sheet) const
{
    return m_last && between(*m_last, printOf(frame, sheet), frame).empty();
}

void Damage::lose()
{
    m_last.reset();
}
}
