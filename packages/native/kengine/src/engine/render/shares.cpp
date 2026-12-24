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

Box boxOf(const Rect &rect)
{
    return {static_cast<int>(std::floor(rect.x)), static_cast<int>(std::floor(rect.y)), static_cast<int>(std::ceil(rect.right())), static_cast<int>(std::ceil(rect.bottom()))};
}
}

Region solidPart(const Frame &frame, const Item &item)
{
    if (item.alpha < 1 || item.rect.empty() || (item.color.alpha < 1 && !(item.buffer && opaqueContent(*item.buffer)))) {
        return {};
    }
    if (item.body >= 0 && item.paint != Paint::Whole && item.paint != Paint::Lowest) {
        return {};
    }
    Region region = inner(item.rect, std::ranges::max(item.corners));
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
