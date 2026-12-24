// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shares.h"

#include "glass.h"

#include <algorithm>
#include <cmath>
#include <drm_fourcc.h>

namespace kengine
{
namespace
{
constexpr size_t mostPieces = 24;
constexpr float farAway = 1 << 20;

bool opaqueContent(const Buffer &buffer)
{
    if (const Pixels *pixels = buffer.pixels()) {
        return pixels->opaque;
    }
    const DmaBuffer *dma = buffer.dma();
    return dma && buffer.dmaTexture() && (dma->format == DRM_FORMAT_XRGB8888 || dma->format == DRM_FORMAT_XBGR8888);
}

Region inner(const Rect &rect, float radius)
{
    const auto side = [](float value) {
        return static_cast<int>(std::clamp(value, -farAway, farAway));
    };
    const float inset = std::ceil(std::max(0.0f, radius));
    const int left = side(std::ceil(rect.x));
    const int top = side(std::ceil(rect.y));
    const int right = side(std::floor(rect.right()));
    const int bottom = side(std::floor(rect.bottom()));
    const int cut = side(inset);
    Region region(Box{left + cut, top, right - cut, bottom});
    if (cut > 0) {
        region.add(Box{left, top + cut, right, bottom - cut});
    }
    return region;
}

float settled(float value)
{
    const float whole = std::round(value);
    return std::abs(value - whole) < 0.01f ? whole : value;
}

struct Axis {
    Axis(float at, float length, float from, float share, uint32_t pixels)
        : size(static_cast<int>(pixels))
        , unit(length / (share * static_cast<float>(pixels)))
        , start(at - from * static_cast<float>(pixels) * unit)
        , exact(std::abs(unit - 1) * static_cast<float>(pixels) < 0.01f && std::abs(start - std::round(start)) < 0.01f)
    {
    }
    float place(int pixel, int inwards) const
    {
        const bool edge = exact || pixel <= 0 || pixel >= size;
        return settled(start + static_cast<float>(edge ? pixel : pixel + inwards) * unit);
    }

    int size;
    float unit;
    float start;
    bool exact;
};

Region solidContent(const Item &item)
{
    const Region whole = inner(item.rect, std::ranges::max(item.corners));
    if (item.color.alpha >= 1 || (item.buffer && opaqueContent(*item.buffer))) {
        return whole;
    }
    if (!item.buffer || item.opaque.empty() || item.part.empty()) {
        return {};
    }
    const Axis across(item.rect.x, item.rect.width, item.part.x, item.part.width, item.buffer->width());
    const Axis along(item.rect.y, item.rect.height, item.part.y, item.part.height, item.buffer->height());
    Region region;
    for (const Box &part : item.opaque) {
        const float left = across.place(part.left, 1);
        const float top = along.place(part.top, 1);
        region.add(inner({left, top, across.place(part.right, -1) - left, along.place(part.bottom, -1) - top}, 0));
    }
    region.clip(whole);
    return region;
}

Box boxOf(const Rect &rect)
{
    return {static_cast<int>(std::floor(rect.x)), static_cast<int>(std::floor(rect.y)), static_cast<int>(std::ceil(rect.right())), static_cast<int>(std::ceil(rect.bottom()))};
}
}

Region solidPart(const Frame &frame, const Item &item)
{
    if (item.alpha < 1 || item.rect.empty()) {
        return {};
    }
    if (item.body >= 0 && item.paint != Paint::Whole && item.paint != Paint::Lowest) {
        return {};
    }
    Region region = solidContent(item);
    for (int at = item.clip; at >= 0 && !region.empty(); at = frame.clips[at].outer) {
        region.clip(inner(frame.clips[at].rect, std::ranges::max(frame.clips[at].corners)));
    }
    if (item.body >= 0) {
        const Body &body = frame.bodies[item.body];
        region.clip(inner(body.rect, body.look.corner));
    }
    return region;
}

Shares sharesOf(const Frame &frame, const Region &region, int width, int height)
{
    Shares shares;
    shares.items.resize(frame.items.size());
    Region open = region;
    for (size_t at = frame.items.size(); at-- > 0;) {
        const Item &item = frame.items[at];
        const Rect seen = frame.seen(item, static_cast<float>(width), static_cast<float>(height));
        if (seen.empty()) {
            continue;
        }
        const Box box = boxOf(seen);
        Region own = open;
        own.clip(box);
        if (own.empty()) {
            continue;
        }
        if (own.boxes().size() > mostPieces) {
            own = region;
            own.clip(box);
        }
        shares.items[at] = std::move(own);
        if (item.blur > 0) {
            Region behind = region;
            behind.clip(boxOf(behindGlass(item, Kawase(item.blur), frame.scale, static_cast<float>(width), static_cast<float>(height))));
            open.add(behind);
        } else if (open.boxes().size() <= mostPieces) {
            open.take(solidPart(frame, item));
        }
    }
    shares.ground = std::move(open);
    return shares;
}
}
