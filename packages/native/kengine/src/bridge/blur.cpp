// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "blur.h"

#include "bridge.h"
#include "surface.h"

#include <algorithm>
#include <blur-server.h>
#include <cmath>
#include <limits>

namespace bridge
{
namespace
{
constexpr uint32_t xProperty = 1;
constexpr uint32_t yProperty = 2;
constexpr uint32_t blurProperty = 5;
constexpr uint32_t zoomProperty = 10;
constexpr uint32_t grounded = 32;

constexpr float fullRadius = 34;
constexpr float largestRadius = 256;
constexpr float homeDepth = 0.05f;
constexpr float windowDepth = 0.025f;
constexpr int graceMilliseconds = 100;
constexpr size_t mostPanes = 1024;
constexpr int64_t farthest = 1 << 19;

constexpr int64_t markStart = 1 << 20;
constexpr float markUnit = 1000;
constexpr float cornerMark = 100000;
constexpr float extentMark = 300000;

Box boundsOf(const std::vector<Box> &boxes)
{
    Box all;
    for (const Box &box : boxes) {
        all = all.joined(box);
    }
    return all;
}
}

class Blur : public Linked<Blur>
{
public:
    explicit Blur(wl_resource *)
        : Linked(this)
    {
    }
    void set_region(wl_resource *region)
    {
        const Region *shape = from<Region>(region);
        m_pending = shape ? shape->boxes() : std::vector<Box>{};
    }
    void commit()
    {
        m_current = m_pending;
    }
    const std::vector<Box> &region() const
    {
        return m_current;
    }

private:
    std::vector<Box> m_pending;
    std::vector<Box> m_current;
};

namespace
{
const struct org_kde_kwin_blur_interface blurCalls{
    .commit = on<&Blur::commit>,
    .set_region = on<&Blur::set_region>,
    .release = letGo,
};

const struct org_kde_kwin_blur_manager_interface managerCalls{
    .create =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface) {
            if (Blur *blur = make<Blur>(client, org_kde_kwin_blur_interface, &blurCalls, wl_resource_get_version(manager), id)) {
                from<Surface>(surface)->blur().stage(blur->link());
            }
        },
    .unset = [](wl_client *, wl_resource *, wl_resource *surface) { from<Surface>(surface)->blur().stage({}); },
};
}

Pane Pane::read(const std::vector<Box> &region)
{
    Pane pane;
    for (const Box &box : region) {
        if (box.left < markStart / 2) {
            pane.boxes.push_back(box);
            continue;
        }
        const float density = static_cast<float>(box.height()) / markUnit;
        const float at = static_cast<float>(box.left) / density - static_cast<float>(markStart);
        const float width = static_cast<float>(box.width());
        pane.marked = true;
        pane.density = density;
        if (at < cornerMark / 2) {
            pane.strength = std::clamp(width / density / markUnit - 1, 0.0f, 1.0f);
        } else if (at < (cornerMark + extentMark) / 2) {
            pane.corner = std::max((width - density) / 100, 0.0f);
        } else {
            pane.extent = std::max((width - density) / 10, 0.0f);
        }
    }
    return pane;
}

SurfaceBlur::SurfaceBlur(Surface &surface)
    : m_surface(surface)
{
}

SurfaceBlur::~SurfaceBlur()
{
    stopWaiting();
    for (const uint32_t layer : {m_glass, m_hull}) {
        if (layer) {
            m_surface.client().display().destroy(layer);
        }
    }
}

void SurfaceBlur::stage(Link<Blur> blur)
{
    m_pending = std::move(blur);
}

void SurfaceBlur::cache()
{
    if (m_pending) {
        m_cached = std::exchange(m_pending, std::nullopt);
    }
}

void SurfaceBlur::stopWaiting()
{
    if (m_timer) {
        wl_event_source_remove(std::exchange(m_timer, nullptr));
    }
}

int SurfaceBlur::late(void *data)
{
    auto &self = *static_cast<SurfaceBlur *>(data);
    self.stopWaiting();
    self.m_pane.reset();
    self.place();
    self.m_surface.client().commit({}, self.m_surface.hidden());
    return 0;
}

void SurfaceBlur::apply()
{
    if (const std::optional<Link<Blur>> next = std::exchange(m_cached, std::nullopt)) {
        const Bridge &bridge = m_surface.client().bridge();
        if (*next) {
            const float before = m_pane ? m_pane->strength : 0;
            stopWaiting();
            m_pane = Pane::read((*next)->region());
            if (before <= 0 || m_depth <= 0) {
                m_depth = bridge.showsOthers(m_surface.role() ? m_surface.role()->number() : 0) ? windowDepth : homeDepth;
            }
        } else if (m_pane && !m_timer) {
            m_timer = wl_event_loop_add_timer(bridge.loop(), late, this);
            if (m_timer) {
                wl_event_source_timer_update(m_timer, graceMilliseconds);
            } else {
                m_pane.reset();
            }
        }
    }
    place();
}

SurfaceBlur::Glass SurfaceBlur::glass() const
{
    const Extent size = m_surface.size();
    const Box contents = Box::of(0, 0, size.width, size.height);
    if (!m_pane || contents.empty() || m_pane->strength <= 0 || (m_pane->marked && m_pane->boxes.empty())) {
        return {};
    }
    Glass glass;
    const Box whole = m_pane->boxes.empty() ? contents : boundsOf(m_pane->boxes);
    if (m_pane->marked || m_pane->boxes.empty() || m_pane->boxes.size() > mostPanes) {
        glass.panes = {whole.cut(contents)};
    } else {
        for (const Box &box : m_pane->boxes) {
            glass.panes.push_back(box.cut(contents));
        }
    }
    std::erase_if(glass.panes, [](const Box &box) {
        return box.empty();
    });
    if (glass.panes.empty()) {
        return {};
    }
    glass.anchor = boundsOf(glass.panes);
    glass.hull = m_pane->marked ? whole.cut({-farthest, -farthest, farthest, farthest}) : glass.anchor;
    glass.radius = std::min(fullRadius * m_pane->density * m_pane->strength, largestRadius);
    glass.corner = std::min(m_pane->corner, static_cast<float>(farthest));
    if (m_pane->extent > 0) {
        const auto extent = static_cast<int64_t>(std::ceil(std::min(m_pane->extent, static_cast<float>(farthest))));
        glass.anchor.bottom = std::max(glass.anchor.bottom, glass.anchor.top + extent);
        glass.zoom = 1 - m_pane->strength * m_depth;
    }
    return glass;
}

void SurfaceBlur::place()
{
    const Glass next = glass();
    if (m_shown ? *m_shown == next : next.panes.empty()) {
        return;
    }
    Client &client = m_surface.client();
    kdp::Channel &change = client.change();
    const uint32_t transaction = client.transaction();
    if (!m_hull) {
        m_hull = client.makeLayer();
        m_glass = client.makeLayer();
        kdp::transaction::set_parent(change, transaction, m_hull, m_surface.node());
        kdp::transaction::set_order(change, transaction, m_hull, std::numeric_limits<int32_t>::min());
        kdp::transaction::set_clip(change, transaction, m_hull, 1);
        kdp::transaction::set_parent(change, transaction, m_glass, m_hull);
        kdp::transaction::set_hold(change, transaction, m_hull, grounded);
        kdp::transaction::set_hold(change, transaction, m_glass, grounded);
    }
    m_shown = next;
    kdp::transaction::set_property(change, transaction, m_glass, blurProperty, next.radius);
    if (next.panes.empty()) {
        return;
    }
    const auto real = [](int64_t value) {
        return static_cast<float>(value);
    };
    kdp::transaction::set_property(change, transaction, m_hull, xProperty, real(next.hull.left - m_surface.originX()));
    kdp::transaction::set_property(change, transaction, m_hull, yProperty, real(next.hull.top - m_surface.originY()));
    kdp::transaction::set_size(change, transaction, m_hull, real(next.hull.width()), real(next.hull.height()));
    kdp::transaction::set_corners(change, transaction, m_hull, next.corner, next.corner, next.corner, next.corner);
    kdp::transaction::set_property(change, transaction, m_glass, xProperty, real(next.anchor.left - next.hull.left));
    kdp::transaction::set_property(change, transaction, m_glass, yProperty, real(next.anchor.top - next.hull.top));
    kdp::transaction::set_size(change, transaction, m_glass, real(next.anchor.width()), real(next.anchor.height()));
    kdp::transaction::set_property(change, transaction, m_glass, zoomProperty, next.zoom);
    std::vector<float> panes;
    for (const Box &box : next.panes) {
        panes.insert(panes.end(), {real(box.left - next.anchor.left), real(box.top - next.anchor.top), real(box.width()), real(box.height())});
    }
    kdp::transaction::set_panes(change, transaction, m_glass, std::as_bytes(std::span(panes)));
}

void BlurManager::offer(wl_display *display, bool on)
{
    if (!on && m_global) {
        m_retired.add(std::exchange(m_global, nullptr));
    }
    if (!on || m_global) {
        return;
    }
    m_global = wl_global_create(display, &org_kde_kwin_blur_manager_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, org_kde_kwin_blur_manager_interface, &managerCalls, static_cast<int>(version), id);
    });
}

void BlurManager::clear()
{
    m_retired.clear();
}
}
