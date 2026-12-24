// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shadow.h"

#include "surface.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <shadow-server.h>

namespace bridge
{
namespace
{
using Layout = SurfaceShadow;
constexpr uint32_t xProperty = 1;
constexpr uint32_t yProperty = 2;
constexpr uint32_t alphaProperty = 4;
constexpr uint32_t joined = 16;
constexpr float limit = 1 << 20;

constexpr int smallest = 5;

struct Span {
    float from = 0;
    float to = 0;
    float length() const { return to - from; }
};

struct Tile {
    Span across;
    Span down;
    bool visible() const { return across.length() > 0 && down.length() > 0; }
};

void shareOut(Span &first, Span &second)
{
    if (first.to > second.from) {
        const float middle = (std::min(first.to, second.to) + std::max(first.from, second.from)) / 2;
        first.to = middle;
        second.from = middle;
    }
}

std::array<Tile, Layout::SideCount> tiles(const Layout::State &state, const std::array<float, 4> &geometry)
{
    const auto [x, y, width, height] = geometry;
    const auto [leftOffset, topOffset, rightOffset, bottomOffset] = state.offsets;
    const float left = x - leftOffset;
    const float top = y - topOffset;
    const float right = x + width + rightOffset;
    const float bottom = y + height + bottomOffset;
    const auto w = [&](Layout::Side side) { return state.images[side] ? static_cast<float>(state.images[side]->width()) : 0.0f; };
    const auto h = [&](Layout::Side side) { return state.images[side] ? static_cast<float>(state.images[side]->height()) : 0.0f; };
    const float leftMargin = std::max({w(Layout::TopLeft), w(Layout::Left), w(Layout::BottomLeft)});
    const float topMargin = std::max({h(Layout::TopLeft), h(Layout::Top), h(Layout::TopRight)});
    const float rightMargin = std::max({w(Layout::TopRight), w(Layout::Right), w(Layout::BottomRight)});
    const float bottomMargin = std::max({h(Layout::BottomRight), h(Layout::Bottom), h(Layout::BottomLeft)});
    const auto across = [&](Layout::Side side, bool far) {
        const float length = w(side);
        if (!state.images[side]) {
            const float at = far ? right - rightMargin : left + leftMargin;
            return Span{at, at};
        }
        return far ? Span{right - length, right} : Span{left, left + length};
    };
    const auto down = [&](Layout::Side side, bool far) {
        const float length = h(side);
        if (!state.images[side]) {
            const float at = far ? bottom - bottomMargin : top + topMargin;
            return Span{at, at};
        }
        return far ? Span{bottom - length, bottom} : Span{top, top + length};
    };
    Tile topLeft{across(Layout::TopLeft, false), down(Layout::TopLeft, false)};
    Tile topRight{across(Layout::TopRight, true), down(Layout::TopRight, false)};
    Tile bottomRight{across(Layout::BottomRight, true), down(Layout::BottomRight, true)};
    Tile bottomLeft{across(Layout::BottomLeft, false), down(Layout::BottomLeft, true)};
    shareOut(topLeft.across, topRight.across);
    shareOut(bottomLeft.across, bottomRight.across);
    shareOut(topLeft.down, bottomLeft.down);
    shareOut(topRight.down, bottomRight.down);
    Tile middleTop{{topLeft.across.to, topRight.across.from}, {top, top + h(Layout::Top)}};
    Tile middleRight{{right - w(Layout::Right), right}, {topRight.down.to, bottomRight.down.from}};
    Tile middleBottom{{bottomLeft.across.to, bottomRight.across.from}, {bottom - h(Layout::Bottom), bottom}};
    Tile middleLeft{{left, left + w(Layout::Left)}, {topLeft.down.to, bottomLeft.down.from}};
    shareOut(middleLeft.across, middleRight.across);
    shareOut(middleTop.down, middleBottom.down);
    return {middleLeft, topLeft, middleTop, topRight, middleRight, bottomRight, middleBottom, bottomLeft};
}

std::array<float, 4> shown(Layout::Side side, const Tile &tile, float width, float height)
{
    const bool atRight = side == Layout::TopRight || side == Layout::Right || side == Layout::BottomRight;
    const bool atBottom = side == Layout::BottomRight || side == Layout::Bottom || side == Layout::BottomLeft;
    const float across = side == Layout::Top || side == Layout::Bottom ? width : std::min(tile.across.length(), width);
    const float down = side == Layout::Left || side == Layout::Right ? height : std::min(tile.down.length(), height);
    return {atRight ? width - across : 0, atBottom ? height - down : 0, across, down};
}
}

class Shadow
{
public:
    Shadow(wl_resource *, Surface &surface)
        : m_surface(surface.link())
    {
        m_state.owner = this;
    }
    ~Shadow()
    {
        if (m_surface) {
            m_surface->shadow().remove(*this);
        }
    }

    void commit()
    {
        if (m_surface) {
            m_surface->shadow().stage(m_state);
        }
    }
    template<Layout::Side side>
    void attach(wl_resource *buffer)
    {
        if (m_surface) {
            m_state.images[side] = Image::of(buffer);
        }
    }
    template<Layout::Offset side>
    void offset(wl_fixed_t value)
    {
        m_state.offsets[side] = std::clamp(static_cast<float>(wl_fixed_to_double(value)), -limit, limit);
    }

private:
    Link<Surface> m_surface;
    Layout::State m_state;
};

namespace
{
const struct org_kde_kwin_shadow_interface shadowCalls{
    .commit = on<&Shadow::commit>,
    .attach_left = on<&Shadow::attach<Layout::Left>>,
    .attach_top_left = on<&Shadow::attach<Layout::TopLeft>>,
    .attach_top = on<&Shadow::attach<Layout::Top>>,
    .attach_top_right = on<&Shadow::attach<Layout::TopRight>>,
    .attach_right = on<&Shadow::attach<Layout::Right>>,
    .attach_bottom_right = on<&Shadow::attach<Layout::BottomRight>>,
    .attach_bottom = on<&Shadow::attach<Layout::Bottom>>,
    .attach_bottom_left = on<&Shadow::attach<Layout::BottomLeft>>,
    .set_left_offset = on<&Shadow::offset<Layout::LeftOffset>>,
    .set_top_offset = on<&Shadow::offset<Layout::TopOffset>>,
    .set_right_offset = on<&Shadow::offset<Layout::RightOffset>>,
    .set_bottom_offset = on<&Shadow::offset<Layout::BottomOffset>>,
    .destroy = letGo,
};

const struct org_kde_kwin_shadow_manager_interface managerCalls{
    .create = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *resource) {
        make<Shadow>(client, org_kde_kwin_shadow_interface, &shadowCalls, wl_resource_get_version(manager), id, *from<Surface>(resource));
    },
    .unset = [](wl_client *, wl_resource *, wl_resource *resource) { from<Surface>(resource)->shadow().stage({}); },
    .destroy = letGo,
};
}

SurfaceShadow::SurfaceShadow(Surface &surface)
    : m_surface(surface)
{
}

SurfaceShadow::~SurfaceShadow()
{
    for (uint32_t layer : m_layers) {
        if (layer) {
            m_surface.client().display().destroy(layer);
        }
    }
}

void SurfaceShadow::stage(const State &state)
{
    m_pending = state;
}

void SurfaceShadow::cache()
{
    if (m_pending) {
        m_cached = std::exchange(m_pending, std::nullopt);
    }
}

bool SurfaceShadow::apply()
{
    auto &client = m_surface.client();
    const auto transaction = client.transaction();
    const bool changed = m_cached.has_value();
    if (changed) {
        m_active = std::move(*std::exchange(m_cached, std::nullopt));
        std::array<std::pair<Image *, uint32_t>, SideCount> buffers{};
        for (size_t i = 0; i < m_layers.size(); ++i) {
            auto *image = m_active.images[i].get();
            if (!image && !m_layers[i]) {
                continue;
            }
            uint32_t buffer = 0;
            if (image) {
                const auto previous = std::find_if(buffers.begin(), buffers.begin() + i, [image](const auto &entry) {
                    return entry.first == image;
                });
                if (previous != buffers.begin() + i) {
                    buffer = previous->second;
                } else if (image->copied()) {
                    auto &copies = m_copies[i];
                    if (!copies) {
                        copies = std::make_unique<Copies>(client);
                    }
                    copies->damage(Box::of(0, 0, image->width(), image->height()));
                    buffer = copies->take(*image);
                    image->letGo();
                } else {
                    buffer = image->use();
                }
                if (!buffer) {
                    return false;
                }
                buffers[i] = {image, buffer};
            }
            if (!m_layers[i]) {
                m_layers[i] = client.makeLayer();
                kdp::transaction::set_parent(client.change(), transaction, m_layers[i], m_surface.node());
                kdp::transaction::set_order(client.change(), transaction, m_layers[i], std::numeric_limits<int32_t>::min() + 1);
                kdp::transaction::set_input(client.change(), transaction, m_layers[i], 1, 0, 0, 0, 0);
                kdp::transaction::set_hold(client.change(), transaction, m_layers[i], joined);
            }
            kdp::transaction::set_buffer(client.change(), transaction, m_layers[i], buffer, 1);
        }
    }

    const Extent size = m_surface.size();
    const std::array geometry{-static_cast<float>(m_surface.originX()), -static_cast<float>(m_surface.originY()),
                              static_cast<float>(size.width), static_cast<float>(size.height)};
    if (!m_active.owner || (!changed && geometry == m_geometry)) {
        return true;
    }
    m_geometry = geometry;
    const auto slices = tiles(m_active, geometry);
    for (size_t i = 0; i < m_layers.size(); ++i) {
        if (!m_active.images[i]) {
            continue;
        }
        const Tile &tile = slices[i];
        const float x = tile.across.from;
        const float y = tile.down.from;
        const float width = tile.across.length();
        const float height = tile.down.length();
        const bool visible = m_surface.content() && size.width >= smallest && size.height >= smallest && tile.visible() && width <= limit && height <= limit
            && std::abs(x) <= limit && std::abs(y) <= limit;
        kdp::transaction::set_property(client.change(), transaction, m_layers[i], alphaProperty, visible ? 1 : 0);
        if (visible) {
            const Image &image = *m_active.images[i];
            const auto [cropX, cropY, cropWidth, cropHeight] = shown(static_cast<Side>(i), tile, static_cast<float>(image.width()), static_cast<float>(image.height()));
            kdp::transaction::set_property(client.change(), transaction, m_layers[i], xProperty, x);
            kdp::transaction::set_property(client.change(), transaction, m_layers[i], yProperty, y);
            kdp::transaction::set_crop(client.change(), transaction, m_layers[i], cropX, cropY, cropWidth, cropHeight);
            kdp::transaction::set_size(client.change(), transaction, m_layers[i], width, height);
        }
    }
    return true;
}

void SurfaceShadow::remove(const Shadow &owner)
{
    if (m_pending && m_pending->owner == &owner) {
        m_pending.reset();
    }
    if (m_cached && m_cached->owner == &owner) {
        m_cached.reset();
    }
    if (m_active.owner == &owner) {
        auto &client = m_surface.client();
        m_active = {};
        for (uint32_t layer : m_layers) {
            if (layer) {
                kdp::transaction::set_buffer(client.change(), client.transaction(), layer, 0, 1);
            }
        }
        client.commit({}, m_surface.hidden());
    }
}

void announceShadow(wl_display *display)
{
    wl_global_create(display, &org_kde_kwin_shadow_manager_interface, 2, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, org_kde_kwin_shadow_manager_interface, &managerCalls, static_cast<int>(version), id);
    });
}
}
