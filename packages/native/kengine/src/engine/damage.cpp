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

bool touches(const Region &region, const Box &box)
{
    return std::ranges::any_of(region.boxes(), [&box](const Box &piece) {
        return piece.left < box.right && box.left < piece.right && piece.top < box.bottom && box.top < piece.bottom;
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

bool Damage::same(const Print &old, const Mark &before, const Print &now, const Mark &after)
{
    if (before.revision != after.revision || before.buffer.owner_before(after.buffer) || after.buffer.owner_before(before.buffer) || !(before.item == after.item)) {
        return false;
    }
    if ((before.body < 0) != (after.body < 0) || (before.body >= 0 && old.bodies[before.body] != now.bodies[after.body])) {
        return false;
    }
    return sameClips(old.clips, before.clip, now.clips, after.clip);
}

Region Damage::between(const Print &old, const Print &now)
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
    for (const Mark &mark : now.marks) {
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
        if (below || !same(old, before, now, mark)) {
            region.add(before.box);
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
    m_past.push_front(m_last ? between(*m_last, print) : Region(whole));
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

void Damage::lose()
{
    m_last.reset();
}
}
