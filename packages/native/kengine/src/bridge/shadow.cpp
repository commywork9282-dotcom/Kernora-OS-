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

struct Tile {
    float x;
    float y;
    float width;
    float height;
};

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
    return {{
        {left, top + h(Layout::TopLeft), w(Layout::Left), bottom - top - h(Layout::TopLeft) - h(Layout::BottomLeft)},
        {left, top, w(Layout::TopLeft), h(Layout::TopLeft)},
        {left + w(Layout::TopLeft), top, right - left - w(Layout::TopLeft) - w(Layout::TopRight), h(Layout::Top)},
        {right - w(Layout::TopRight), top, w(Layout::TopRight), h(Layout::TopRight)},
        {right - w(Layout::Right), top + h(Layout::TopRight), w(Layout::Right), bottom - top - h(Layout::TopRight) - h(Layout::BottomRight)},
        {right - w(Layout::BottomRight), bottom - h(Layout::BottomRight), w(Layout::BottomRight), h(Layout::BottomRight)},
        {left + w(Layout::BottomLeft), bottom - h(Layout::Bottom), right - left - w(Layout::BottomLeft) - w(Layout::BottomRight), h(Layout::Bottom)},
        {left, bottom - h(Layout::BottomLeft), w(Layout::BottomLeft), h(Layout::BottomLeft)},
    }};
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
        const auto [x, y, width, height] = slices[i];
        const bool visible = m_surface.content() && width > 0 && height > 0 && width <= limit && height <= limit
            && std::abs(x) <= limit && std::abs(y) <= limit;
        kdp::transaction::set_property(client.change(), transaction, m_layers[i], alphaProperty, visible ? 1 : 0);
        if (visible) {
            kdp::transaction::set_property(client.change(), transaction, m_layers[i], xProperty, x);
            kdp::transaction::set_property(client.change(), transaction, m_layers[i], yProperty, y);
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
