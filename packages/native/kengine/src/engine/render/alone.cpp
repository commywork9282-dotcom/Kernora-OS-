// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "alone.h"

#include "shares.h"

#include <algorithm>
#include <cmath>

namespace kengine
{
namespace
{
constexpr size_t mostClear = 64;

bool same(float one, float other)
{
    return std::abs(one - other) < 0.01f;
}

bool clear(const Buffer &buffer)
{
    const Pixels *pixels = buffer.pixels();
    return pixels && !pixels->opaque && uint64_t{buffer.width()} * buffer.height() <= mostClear && pixels->data.size() <= mostClear * sizeof(uint32_t)
        && std::ranges::all_of(pixels->data, [](std::byte part) { return part == std::byte{0}; });
}

bool nothing(const Frame &frame, const Item &item, const Rect &screen)
{
    if (frame.seen(item, screen.width, screen.height).empty()) {
        return true;
    }
    if (item.body >= 0 && item.paint != Paint::Whole) {
        return false;
    }
    if (item.alpha <= 0 || item.rect.intersected(screen).empty()) {
        return true;
    }
    return item.color.alpha <= 0 && item.blur <= 0 && item.body < 0 && (!item.buffer || clear(*item.buffer));
}

bool untouched(const Frame &frame, const Item &item, const Rect &screen)
{
    if (item.alpha < 1 || item.blur > 0 || item.dim != 0 || item.light != 1 || item.group >= 0 || item.negative || item.flood.alpha > 0 || !item.panes.empty()) {
        return false;
    }
    if (item.body >= 0 && (item.paint != Paint::Whole || frame.bodies[item.body].look.line > 0 || frame.bodies[item.body].look.corner > 0)) {
        return false;
    }
    const Rect &rect = item.rect;
    const Rect &part = item.part;
    return same(rect.x, 0) && same(rect.y, 0) && same(rect.width, screen.width) && same(rect.height, screen.height) && part == Rect{0, 0, 1, 1}
        && static_cast<float>(item.buffer->width()) == screen.width && static_cast<float>(item.buffer->height()) == screen.height;
}
}

std::shared_ptr<Buffer> aloneOn(const Frame &frame, int width, int height)
{
    if (frame.wave || !frame.lens.plain() || !frame.tone.plain()) {
        return {};
    }
    const Rect screen{0, 0, static_cast<float>(width), static_cast<float>(height)};
    const auto top = std::find_if(frame.items.rbegin(), frame.items.rend(), [&](const Item &item) { return !nothing(frame, item, screen); });
    if (top == frame.items.rend() || !top->buffer || !top->buffer->dma() || !top->buffer->dmaTexture() || !untouched(frame, *top, screen)) {
        return {};
    }
    Region open(Box{0, 0, width, height});
    open.take(solidPart(frame, *top));
    return open.empty() ? top->buffer : nullptr;
}
}
