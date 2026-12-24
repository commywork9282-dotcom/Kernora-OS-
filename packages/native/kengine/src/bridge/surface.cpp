// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface.h"

#include "blur.h"
#include "shadow.h"
#include "sync.h"

#include "bridge.h"
#include "seat.h"
#include "pointer_extensions.h"

#include <algorithm>
#include <array>
#include <alpha-modifier-v1-server.h>
#include <cmath>
#include <fractional-scale-v1-server.h>
#include <presentation-time-server.h>
#include <viewporter-server.h>

namespace bridge
{
class Viewport final : public Linked<Viewport>
{
public:
    Viewport(wl_resource *resource, Surface &surface)
        : Linked(this)
        , m_resource(resource)
        , m_surface(surface.link())
    {
    }
    ~Viewport()
    {
        if (m_surface) {
            m_surface->pending().source.emplace(std::nullopt);
            m_surface->pending().destination.emplace(std::nullopt);
        }
    }
    void set_source(wl_fixed_t x, wl_fixed_t y, wl_fixed_t width, wl_fixed_t height)
    {
        const Part part{wl_fixed_to_double(x), wl_fixed_to_double(y), wl_fixed_to_double(width), wl_fixed_to_double(height)};
        const bool unset = part == Part{-1, -1, -1, -1};
        if (!alive()) {
            return;
        }
        if (!unset && (part.x < 0 || part.y < 0 || part.width <= 0 || part.height <= 0)) {
            wl_resource_post_error(m_resource, WP_VIEWPORT_ERROR_BAD_VALUE, "bad source");
            return;
        }
        m_surface->pending().source.emplace(unset ? std::nullopt : std::optional(part));
    }
    void set_destination(int32_t width, int32_t height)
    {
        const bool unset = width == -1 && height == -1;
        if (!alive()) {
            return;
        }
        if (!unset && (width <= 0 || height <= 0)) {
            wl_resource_post_error(m_resource, WP_VIEWPORT_ERROR_BAD_VALUE, "bad destination");
            return;
        }
        m_surface->pending().destination.emplace(unset ? std::nullopt : std::optional(Extent{width, height}));
    }
    wl_resource *resource() const
    {
        return m_resource;
    }

private:
    bool alive()
    {
        if (!m_surface) {
            wl_resource_post_error(m_resource, WP_VIEWPORT_ERROR_NO_SURFACE, "the surface is gone");
        }
        return bool(m_surface);
    }

    wl_resource *m_resource;
    Link<Surface> m_surface;
};

class Transparency final : public Linked<Transparency>
{
public:
    Transparency(wl_resource *resource, Surface &surface)
        : Linked(this)
        , m_resource(resource)
        , m_surface(surface.link())
    {
    }
    ~Transparency()
    {
        if (m_surface) {
            m_surface->pending().alpha = 1.0;
        }
    }
    void set_multiplier(uint32_t factor)
    {
        if (!alive()) {
            return;
        }
        m_surface->pending().alpha = factor / 4294967295.0;
    }

private:
    bool alive()
    {
        if (!m_surface) {
            wl_resource_post_error(m_resource, WP_ALPHA_MODIFIER_SURFACE_V1_ERROR_NO_SURFACE, "the surface is gone");
        }
        return bool(m_surface);
    }

    wl_resource *m_resource;
    Link<Surface> m_surface;
};

class Fraction final : public Linked<Fraction>
{
public:
    Fraction(wl_resource *resource, Surface &surface)
        : Linked(this)
        , m_resource(resource)
    {
        prefer(surface.preferred());
    }
    void prefer(float scale)
    {
        wp_fractional_scale_v1_send_preferred_scale(m_resource, static_cast<uint32_t>(std::lround(scale * 120)));
    }

private:
    wl_resource *m_resource;
};

namespace
{
constexpr uint32_t placeX = 1;
constexpr uint32_t placeY = 2;
constexpr uint32_t alphaProperty = 4;
constexpr size_t mostOpaque = 64;

const struct wl_surface_interface surfaceCalls = {
    .destroy = letGo,
    .attach = on<&Surface::attach>,
    .damage = on<&Surface::damage>,
    .frame = on<&Surface::frame>,
    .set_opaque_region = on<&Surface::set_opaque_region>,
    .set_input_region = on<&Surface::set_input_region>,
    .commit = on<&Surface::commit>,
    .set_buffer_transform = on<&Surface::set_buffer_transform>,
    .set_buffer_scale = on<&Surface::set_buffer_scale>,
    .damage_buffer = on<&Surface::damage_buffer>,
    .offset = on<&Surface::offset>,
};

const struct wl_compositor_interface compositorCalls = {
    .create_surface =
        [](wl_client *client, wl_resource *compositor, uint32_t id) {
            make<Surface>(client, wl_surface_interface, &surfaceCalls, wl_resource_get_version(compositor), id);
        },
    .create_region = Region::create,
};

const struct wl_subsurface_interface childCalls = {
    .destroy = letGo,
    .set_position = on<&Child::set_position>,
    .place_above = on<&Child::place_above>,
    .place_below = on<&Child::place_below>,
    .set_sync = on<&Child::set_sync>,
    .set_desync = on<&Child::set_desync>,
};

bool below(const Surface &surface, const Surface &above)
{
    const Surface *at = &surface;
    while (at) {
        if (at == &above) {
            return true;
        }
        const auto *child = at->kind() == RoleKind::Child ? dynamic_cast<const Child *>(at->role()) : nullptr;
        at = child ? child->parent() : nullptr;
    }
    return false;
}

const struct wl_subcompositor_interface subcompositorCalls = {
    .destroy = letGo,
    .get_subsurface =
        [](wl_client *client, wl_resource *subcompositor, uint32_t id, wl_resource *surface, wl_resource *parent) {
            Surface *own = from<Surface>(surface);
            Surface *above = from<Surface>(parent);
            if (own == above || below(*above, *own)) {
                wl_resource_post_error(subcompositor, WL_SUBCOMPOSITOR_ERROR_BAD_PARENT, "a surface cannot be its own parent");
                return;
            }
            if (own->role() || !own->take(RoleKind::Child)) {
                wl_resource_post_error(subcompositor, WL_SUBCOMPOSITOR_ERROR_BAD_SURFACE, "the surface has another role");
                return;
            }
            make<Child>(client, wl_subsurface_interface, &childCalls, wl_resource_get_version(subcompositor), id, *own, *above);
        },
};

const struct wp_viewport_interface viewportCalls = {
    .destroy = letGo,
    .set_source = on<&Viewport::set_source>,
    .set_destination = on<&Viewport::set_destination>,
};

const struct wp_viewporter_interface viewporterCalls = {
    .destroy = letGo,
    .get_viewport =
        [](wl_client *client, wl_resource *viewporter, uint32_t id, wl_resource *target) {
            Surface *surface = from<Surface>(target);
            if (surface->viewport) {
                wl_resource_post_error(viewporter, WP_VIEWPORTER_ERROR_VIEWPORT_EXISTS, "the surface has a viewport");
                return;
            }
            if (Viewport *made = make<Viewport>(client, wp_viewport_interface, &viewportCalls, wl_resource_get_version(viewporter), id, *surface)) {
                surface->viewport = made->link();
            }
        },
};

const struct wp_alpha_modifier_surface_v1_interface transparencyCalls = {
    .destroy = letGo,
    .set_multiplier = on<&Transparency::set_multiplier>,
};

const struct wp_alpha_modifier_v1_interface alphaModifierCalls = {
    .destroy = letGo,
    .get_surface =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *target) {
            Surface *surface = from<Surface>(target);
            if (surface->transparency) {
                wl_resource_post_error(manager, WP_ALPHA_MODIFIER_V1_ERROR_ALREADY_CONSTRUCTED, "the surface has an alpha modifier");
                return;
            }
            if (Transparency *made = make<Transparency>(client, wp_alpha_modifier_surface_v1_interface, &transparencyCalls,
                                                        wl_resource_get_version(manager), id, *surface)) {
                surface->transparency = made->link();
            }
        },
};

const struct wp_fractional_scale_v1_interface fractionCalls = {
    .destroy = letGo,
};

const struct wp_fractional_scale_manager_v1_interface fractionManagerCalls = {
    .destroy = letGo,
    .get_fractional_scale =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *target) {
            Surface *surface = from<Surface>(target);
            if (surface->fraction) {
                wl_resource_post_error(manager, WP_FRACTIONAL_SCALE_MANAGER_V1_ERROR_FRACTIONAL_SCALE_EXISTS, "the surface has a fractional scale");
                return;
            }
            if (Fraction *made = make<Fraction>(client, wp_fractional_scale_v1_interface, &fractionCalls, wl_resource_get_version(manager), id, *surface)) {
                surface->fraction = made->link();
            }
        },
};

const struct wp_presentation_interface presentationCalls = {
    .destroy = letGo,
    .feedback =
        [](wl_client *client, wl_resource *presentation, wl_resource *target, uint32_t id) {
            auto &surface = *from<Surface>(target);
            if (FrameAnswer *answer = FrameAnswer::feedback(client, wl_resource_get_version(presentation), id, surface)) {
                surface.pending().answers.push_back(answer->link());
            }
        },
};

template<const wl_interface &Interface, const auto &Calls>
void bindPlain(wl_client *client, void *, uint32_t version, uint32_t id)
{
    makePlain(client, Interface, &Calls, static_cast<int>(version), id);
}

constexpr size_t mostParts = 16;

Box joined(const std::vector<Box> &parts)
{
    Box all;
    for (const Box &part : parts) {
        all = all.joined(part);
    }
    return all;
}

void note(std::vector<Box> &parts, const Box &part)
{
    const auto holds = [&part](const Box &there) {
        return there.cut(part) == part;
    };
    if (part.empty() || std::ranges::any_of(parts, holds)) {
        return;
    }
    parts.push_back(part);
    if (parts.size() > mostParts) {
        parts = {joined(parts)};
    }
}
}

void State::take(State newer)
{
    if (newer.image) {
        if (image && *image && image != newer.image) {
            (*image)->letGo();
        }
        image = std::move(newer.image);
        ready = std::move(newer.ready);
        use = std::move(newer.use);
    }
    shiftX += newer.shiftX;
    shiftY += newer.shiftY;
    for (const Box &part : newer.surfaceDamage) {
        note(surfaceDamage, part);
    }
    for (const Box &part : newer.imageDamage) {
        note(imageDamage, part);
    }
    if (newer.input) {
        input = std::move(newer.input);
    }
    if (newer.opaque) {
        opaque = std::move(newer.opaque);
    }
    if (newer.scale) {
        scale = newer.scale;
    }
    if (newer.transform) {
        transform = newer.transform;
    }
    if (newer.source) {
        source = newer.source;
    }
    if (newer.destination) {
        destination = newer.destination;
    }
    if (newer.alpha) {
        alpha = newer.alpha;
    }
    std::ranges::move(newer.answers, std::back_inserter(answers));
}

Child::Child(wl_resource *resource, Surface &surface, Surface &parent)
    : m_resource(resource)
    , m_surface(&surface)
    , m_parent(&parent)
{
    surface.setRole(this);
    surface.prefer(parent.preferred());
    surface.setScreens(parent.screens());
    parent.addChild(surface);
}

Child::~Child()
{
    if (m_surface) {
        if (m_hung) {
            Client &client = m_surface->client();
            kdp::transaction::set_parent(client.change(), client.transaction(), m_surface->node(), 0);
            client.commit({}, false);
        }
        if (m_parent) {
            m_parent->dropChild(*m_surface);
        }
        m_surface->setRole(nullptr);
    }
}

void Child::set_position(int32_t x, int32_t y)
{
    m_pending = {x, y};
}

void Child::restack(wl_resource *sibling, bool above)
{
    if (!m_surface || !m_parent) {
        return;
    }
    Surface *other = from<Surface>(sibling);
    std::vector<Surface *> &stack = m_parent->nextStack();
    if (other == m_surface || std::ranges::find(stack, other) == stack.end()) {
        wl_resource_post_error(m_resource, WL_SUBSURFACE_ERROR_BAD_SURFACE, "not a sibling and not the parent");
        return;
    }
    std::erase(stack, m_surface);
    const auto at = std::ranges::find(stack, other);
    stack.insert(above ? at + 1 : at, m_surface);
}

void Child::place_above(wl_resource *sibling)
{
    restack(sibling, true);
}

void Child::place_below(wl_resource *sibling)
{
    restack(sibling, false);
}

void Child::set_sync()
{
    m_sync = true;
}

void Child::set_desync()
{
    m_sync = false;
    if (m_surface && !waits()) {
        m_surface->applyCached();
    }
}

bool Child::mayCommit(bool)
{
    return true;
}

void Child::applied()
{
    setPresent();
}

bool Child::waits() const
{
    return m_sync || (m_parent && m_parent->role() && m_parent->role()->waits());
}

bool Child::hidden() const
{
    return m_parent && m_parent->hidden();
}

void Child::surfaceGone()
{
    if (m_parent) {
        m_parent->dropChild(*m_surface);
    }
    m_surface = nullptr;
}

void Child::parentGone()
{
    m_parent = nullptr;
    m_present = false;
    m_hung = false;
}

void Child::parentCommitted()
{
    m_cached = m_pending;
}

void Child::place()
{
    if (!m_surface || !m_parent) {
        return;
    }
    m_present = true;
    m_spot = m_cached;
    const std::pair<float, float> at{static_cast<float>(m_spot.x - m_parent->originX()), static_cast<float>(m_spot.y - m_parent->originY())};
    if (m_shown != at) {
        m_shown = at;
        Client &client = m_surface->client();
        kdp::transaction::set_property(client.change(), client.transaction(), m_surface->node(), placeX, at.first);
        kdp::transaction::set_property(client.change(), client.transaction(), m_surface->node(), placeY, at.second);
    }
    setPresent();
}

void Child::setPresent()
{
    const bool hung = m_surface && m_parent && m_present && m_surface->content();
    if (hung != m_hung) {
        m_hung = hung;
        Client &client = m_surface->client();
        kdp::transaction::set_parent(client.change(), client.transaction(), m_surface->node(), hung ? m_parent->node() : 0);
    }
}

int32_t Child::x() const
{
    return m_spot.x;
}

int32_t Child::y() const
{
    return m_spot.y;
}

const Surface *Child::parent() const
{
    return m_parent;
}

void Surface::announce(wl_display *display)
{
    wl_global_create(display, &wl_compositor_interface, 6, nullptr, bindPlain<wl_compositor_interface, compositorCalls>);
    wl_global_create(display, &wl_subcompositor_interface, 1, nullptr, bindPlain<wl_subcompositor_interface, subcompositorCalls>);
    wl_global_create(display, &wp_viewporter_interface, 1, nullptr, bindPlain<wp_viewporter_interface, viewporterCalls>);
    wl_global_create(display, &wp_alpha_modifier_v1_interface, 1, nullptr, bindPlain<wp_alpha_modifier_v1_interface, alphaModifierCalls>);
    wl_global_create(display, &wp_fractional_scale_manager_v1_interface, 1, nullptr,
                     bindPlain<wp_fractional_scale_manager_v1_interface, fractionManagerCalls>);
    wl_global_create(display, &wp_presentation_interface, 2, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        if (wl_resource *resource = makePlain(client, wp_presentation_interface, &presentationCalls, static_cast<int>(version), id)) {
            wp_presentation_send_clock_id(resource, CLOCK_MONOTONIC);
        }
    });
}

Surface::Surface(wl_resource *resource)
    : Linked(this)
    , m_resource(resource)
    , m_client(Client::of(resource))
    , m_node(m_client.makeLayer())
    , m_picture(m_client.makeLayer())
    , m_copies(m_client)
    , m_preferred(0)
    , m_stack{this}
{
    kdp::transaction::set_parent(m_client.change(), m_client.transaction(), m_picture, m_node);
    m_client.surfaces.push_back(this);
    prefer(m_client.bridge().screens().scale());
    preferTurn(m_client.bridge().screens().turn(0));
}

Surface::~Surface()
{
    m_client.seat().surfaceGone(*this);
    unlink();
    std::erase(m_client.surfaces, this);
    if (m_role) {
        m_role->surfaceGone();
    }
    for (const std::vector<Surface *> &stack : {m_stack, m_stackCached.value_or(std::vector<Surface *>{}), m_stackPending.value_or(std::vector<Surface *>{})}) {
        for (Surface *other : stack) {
            if (other != this) {
                static_cast<Child *>(other->m_role)->parentGone();
            }
        }
    }
    m_shadow.reset();
    m_blur.reset();
    for (const uint32_t layer : {m_picture, m_node}) {
        if (layer) {
            m_client.display().destroy(layer);
        }
    }
}

void Surface::attach(wl_resource *buffer, int32_t x, int32_t y)
{
    if (wl_resource_get_version(m_resource) >= WL_SURFACE_OFFSET_SINCE_VERSION) {
        if (x || y) {
            wl_resource_post_error(m_resource, WL_SURFACE_ERROR_INVALID_OFFSET, "attach has no offset any more");
            return;
        }
    } else {
        offset(x, y);
    }
    m_pending.image = Image::of(buffer);
}

void Surface::damage(int32_t x, int32_t y, int32_t width, int32_t height)
{
    note(m_pending.surfaceDamage, Box::of(x, y, width, height));
}

void Surface::frame(uint32_t callback)
{
    if (FrameAnswer *answer = FrameAnswer::callback(m_client.wayland(), callback)) {
        m_pending.answers.push_back(answer->link());
    }
}

void Surface::set_opaque_region(wl_resource *region)
{
    const Region *shape = from<Region>(region);
    m_pending.opaque = shape ? shape->boxes() : std::vector<Box>{};
}

void Surface::set_input_region(wl_resource *region)
{
    const Region *shape = from<Region>(region);
    m_pending.input.emplace(shape ? std::optional(shape->boxes()) : std::nullopt);
}

void Surface::set_buffer_transform(int32_t transform)
{
    if (transform < WL_OUTPUT_TRANSFORM_NORMAL || transform > WL_OUTPUT_TRANSFORM_FLIPPED_270) {
        wl_resource_post_error(m_resource, WL_SURFACE_ERROR_INVALID_TRANSFORM, "bad transform");
        return;
    }
    m_pending.transform = transform;
}

void Surface::set_buffer_scale(int32_t scale)
{
    if (scale <= 0) {
        wl_resource_post_error(m_resource, WL_SURFACE_ERROR_INVALID_SCALE, "bad scale");
        return;
    }
    m_pending.scale = scale;
}

void Surface::damage_buffer(int32_t x, int32_t y, int32_t width, int32_t height)
{
    note(m_pending.imageDamage, Box::of(x, y, width, height));
}

void Surface::offset(int32_t x, int32_t y)
{
    m_pending.shiftX = x;
    m_pending.shiftY = y;
}

void Surface::commit()
{
    if (sync && !sync->accept(m_pending)) {
        return;
    }
    if (m_role && !m_role->mayCommit(m_pending.image ? *m_pending.image != nullptr : m_content)) {
        return;
    }
    if (m_pending.image && *m_pending.image) {
        m_used = true;
    }
    for (Surface *other : nextOrCurrent()) {
        if (other != this) {
            static_cast<Child *>(other->m_role)->parentCommitted();
        }
    }
    if (m_stackPending) {
        m_stackCached = std::exchange(m_stackPending, std::nullopt);
    }
    if (m_shadow) {
        m_shadow->cache();
    }
    if (m_blur) {
        m_blur->cache();
    }
    if (constraint) {
        constraint->cache();
    }
    m_cached.take(std::exchange(m_pending, {}));
    m_waiting = true;
    if (!m_role || !m_role->waits()) {
        applyCached();
    }
}

void Surface::applyCached()
{
    if (!m_waiting) {
        return;
    }
    std::vector<Link<FrameAnswer>> answers;
    if (applyState(answers)) {
        m_client.commit(std::move(answers), hidden());
    }
}

bool Surface::applyState(std::vector<Link<FrameAnswer>> &answers)
{
    m_waiting = false;
    State now = std::exchange(m_cached, {});
    std::ranges::move(now.answers, std::back_inserter(answers));
    const bool newInput = now.input.has_value();
    m_scale = now.scale.value_or(m_scale);
    m_transform = now.transform.value_or(m_transform);
    m_source = now.source.value_or(m_source);
    m_destination = now.destination.value_or(m_destination);
    if (now.input) {
        m_input = std::move(*now.input);
    }
    if (now.opaque) {
        m_opaque = std::move(*now.opaque);
    }
    if (now.alpha && *now.alpha != m_alpha) {
        m_alpha = *now.alpha;
        kdp::transaction::set_property(m_client.change(), m_client.transaction(), m_picture, alphaProperty, static_cast<float>(m_alpha));
    }

    if (now.image) {
        uint32_t buffer = 0;
        kdp::UniqueFd ready;
        std::vector<Box> changed;
        if (Image *image = now.image->get()) {
            m_imageWidth = image->width();
            m_imageHeight = image->height();
            changed = damaged(now, *image);
            if (image->copied()) {
                m_copies.damage(joined(changed));
                buffer = m_copies.take(*image);
                image->letGo();
            } else {
                buffer = image->use();
            }
            if (!buffer) {
                return false;
            }
        }
        if (buffer && now.use) {
            ready = now.ready.timeline->ready(now.ready.number);
            if (!ready) {
                m_client.fail("no fence for a picture");
                return false;
            }
        }
        m_content = buffer != 0;
        kdp::transaction::set_buffer(m_client.change(), m_client.transaction(), m_picture, buffer, 1);
        if (buffer && changed != std::vector{Box::of(0, 0, m_imageWidth, m_imageHeight)}) {
            std::vector<int32_t> rects;
            rects.reserve(changed.size() * 4);
            for (const Box &part : changed) {
                for (const auto side : {part.left, part.top, part.width(), part.height()}) {
                    rects.push_back(static_cast<int32_t>(side));
                }
            }
            kdp::transaction::set_changed(m_client.change(), m_client.transaction(), m_picture, std::as_bytes(std::span(rects)));
        }
        if (ready) {
            kdp::transaction::set_ready(m_client.change(), m_client.transaction(), m_picture, std::move(ready), m_client.keep(std::move(now.use)));
        }
    }
    const Extent before = m_size;
    if (!measure()) {
        return false;
    }
    if (newInput || (before != m_size && m_input)) {
        sendInput();
    }
    sendOpaque();
    if (now.shiftX || now.shiftY) {
        if (m_kind == RoleKind::Cursor) {
            m_client.seat().shiftCursor(*this, now.shiftX, now.shiftY);
        } else if (m_kind == RoleKind::DragIcon) {
            m_client.seat().drag().shiftIcon(*this, now.shiftX, now.shiftY);
        }
    }

    if (m_stackCached) {
        m_stack = std::move(*std::exchange(m_stackCached, std::nullopt));
        const auto own = std::ranges::find(m_stack, this) - m_stack.begin();
        for (size_t i = 0; i < m_stack.size(); ++i) {
            if (m_stack[i] != this) {
                kdp::transaction::set_order(m_client.change(), m_client.transaction(), m_stack[i]->node(), static_cast<int32_t>(static_cast<ptrdiff_t>(i) - own));
            }
        }
    }
    for (Surface *other : m_stack) {
        if (other == this) {
            continue;
        }
        auto *child = static_cast<Child *>(other->m_role);
        if (child->waits() && other->m_waiting && !other->applyState(answers)) {
            return false;
        }
        child->place();
    }
    if (m_role) {
        m_role->applied();
    }
    if (m_shadow && !m_shadow->apply()) {
        return false;
    }
    if (m_blur) {
        m_blur->apply();
    }
    if (constraint) {
        constraint->apply(newInput || before != m_size);
    }
    return true;
}

double Surface::onImage(double at, bool wide) const
{
    const double shown = static_cast<double>(wide ? m_imageWidth : m_imageHeight) / m_scale;
    const double start = m_source ? (wide ? m_source->x : m_source->y) : 0;
    const double length = m_source ? (wide ? m_source->width : m_source->height) : shown;
    const double drawn = m_destination ? (wide ? m_destination->width : m_destination->height) : length;
    return (start + at * length / drawn) * m_scale;
}

std::vector<Box> Surface::damaged(const State &state, const Image &image) const
{
    const Box whole = Box::of(0, 0, image.width(), image.height());
    if (state.surfaceDamage.empty() && state.imageDamage.empty()) {
        return {whole};
    }
    if (!state.surfaceDamage.empty() && m_transform) {
        return {whole};
    }
    const auto across = [&](int64_t at, bool wide, int out) {
        const double place = onImage(static_cast<double>(at), wide);
        return static_cast<int64_t>(std::clamp((out < 0 ? std::floor(place) : std::ceil(place)) + out, -1e6, 1e6));
    };
    std::vector<Box> parts;
    for (const Box &own : state.surfaceDamage) {
        const Box part = m_source || m_destination
            ? Box{across(own.left, true, -1), across(own.top, false, -1), across(own.right, true, 1), across(own.bottom, false, 1)}
            : Box{own.left * m_scale, own.top * m_scale, own.right * m_scale, own.bottom * m_scale};
        note(parts, part.cut(whole));
    }
    for (const Box &own : state.imageDamage) {
        note(parts, own.cut(whole));
    }
    return parts;
}

bool Surface::measure()
{
    if (!m_content) {
        m_size = {};
        return true;
    }
    const bool turned = m_transform % 2;
    const double width = static_cast<double>(turned ? m_imageHeight : m_imageWidth) / m_scale;
    const double height = static_cast<double>(turned ? m_imageWidth : m_imageHeight) / m_scale;
    Extent size{std::max(1, static_cast<int32_t>(width)), std::max(1, static_cast<int32_t>(height))};
    Part crop;
    if (m_source) {
        const Part &part = *m_source;
        wl_resource *owner = viewport ? viewport->resource() : m_resource;
        if (part.x + part.width > width || part.y + part.height > height) {
            wl_resource_post_error(owner, WP_VIEWPORT_ERROR_OUT_OF_BUFFER, "the source is outside of the buffer");
            return false;
        }
        size = {static_cast<int32_t>(part.width), static_cast<int32_t>(part.height)};
        if (!m_destination && (size.width != part.width || size.height != part.height)) {
            wl_resource_post_error(owner, WP_VIEWPORT_ERROR_BAD_SIZE, "a source with a broken size needs a destination");
            return false;
        }
        crop = {part.x * m_scale, part.y * m_scale, part.width * m_scale, part.height * m_scale};
    }
    size = m_destination.value_or(size);
    if (crop != m_crop) {
        m_crop = crop;
        kdp::transaction::set_crop(m_client.change(), m_client.transaction(), m_picture, static_cast<float>(crop.x), static_cast<float>(crop.y),
                                   static_cast<float>(crop.width), static_cast<float>(crop.height));
    }
    if (size != m_size) {
        const float scale = m_client.bridge().xscale(m_client.wayland());
        m_size = size;
        kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_picture, size.width / scale, size.height / scale);
    }
    return true;
}

void Surface::sendOpaque()
{
    if (!m_content) {
        return;
    }
    const Box whole = Box::of(0, 0, m_imageWidth, m_imageHeight);
    const auto place = [this](int64_t at, bool wide, bool up) {
        const double exact = std::clamp(onImage(static_cast<double>(at), wide), 0.0, 1e6);
        const double near = std::round(exact);
        return static_cast<int64_t>(std::abs(exact - near) < 1e-3 ? near : up ? std::ceil(exact) : std::floor(exact));
    };
    std::vector<Box> parts;
    if (!m_transform) {
        for (const Box &own : m_opaque) {
            const Box part = Box{place(own.left, true, true), place(own.top, false, true), place(own.right, true, false), place(own.bottom, false, false)}.cut(whole);
            if (!part.empty()) {
                parts.push_back(part);
            }
        }
    }
    if (parts.size() > mostOpaque) {
        std::ranges::partial_sort(parts, parts.begin() + mostOpaque, std::ranges::greater{}, [](const Box &part) { return part.width() * part.height(); });
        parts.resize(mostOpaque);
    }
    std::vector<int32_t> rects;
    for (const Box &part : parts) {
        for (const auto side : {part.left, part.top, part.width(), part.height()}) {
            rects.push_back(static_cast<int32_t>(side));
        }
    }
    if (rects != m_solid) {
        m_solid = std::move(rects);
        kdp::transaction::set_opaque(m_client.change(), m_client.transaction(), m_picture, std::as_bytes(std::span(m_solid)));
    }
}

void Surface::sendInput()
{
    Box box;
    if (m_input) {
        for (const Box &piece : *m_input) {
            box = box.joined(piece);
        }
        box = box.cut(Box::of(0, 0, m_size.width, m_size.height));
    }
    const float scale = m_client.bridge().xscale(m_client.wayland());
    kdp::transaction::set_input(m_client.change(), m_client.transaction(), m_picture, m_input ? 1 : 0, box.left / scale,
                                box.top / scale, box.width() / scale, box.height() / scale);
}

void Surface::rescale()
{
    if (!m_content) {
        return;
    }
    const float scale = m_client.bridge().xscale(m_client.wayland());
    kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_picture, m_size.width / scale, m_size.height / scale);
    sendOrigin();
    sendInput();
    if (constraint) {
        constraint->apply(true, false);
    }
    if (m_kind == RoleKind::Xwayland && m_role) {
        m_role->applied();
    }
}

wl_resource *Surface::resource() const
{
    return m_resource;
}

Client &Surface::client() const
{
    return m_client;
}

uint32_t Surface::node() const
{
    return m_node;
}

uint32_t Surface::root() const
{
    return m_role ? m_role->root(m_node) : m_node;
}

uint32_t Surface::picture() const
{
    return m_picture;
}

Surface::Remains Surface::leave()
{
    return {std::exchange(m_node, 0), std::exchange(m_picture, 0)};
}

SurfaceShadow &Surface::shadow()
{
    if (!m_shadow) {
        m_shadow = std::make_unique<SurfaceShadow>(*this);
    }
    return *m_shadow;
}

SurfaceBlur &Surface::blur()
{
    if (!m_blur) {
        m_blur = std::make_unique<SurfaceBlur>(*this);
    }
    return *m_blur;
}

void Surface::setFraming(std::optional<bool> wanted, std::optional<bool> Framing::*way)
{
    m_framing.*way = wanted;
    if (m_role) {
        m_role->framingChanged();
    }
}

bool Surface::framed() const
{
    return m_framing.modern.value_or(m_framing.classic.value_or(false));
}

void Surface::setColours(std::string colours)
{
    if (m_colours != colours) {
        m_colours = std::move(colours);
        if (m_role) {
            m_role->coloursChanged();
        }
    }
}

const std::string &Surface::colours() const
{
    return m_colours;
}

State &Surface::pending()
{
    return m_pending;
}

bool Surface::take(RoleKind kind)
{
    if (m_kind != RoleKind::None && m_kind != kind) {
        return false;
    }
    m_kind = kind;
    return true;
}

RoleKind Surface::kind() const
{
    return m_kind;
}

void Surface::setRole(Role *role)
{
    m_role = role;
}

Role *Surface::role() const
{
    return m_role;
}

bool Surface::content() const
{
    return m_content;
}

bool Surface::everUsed() const
{
    return m_used;
}

bool Surface::hidden() const
{
    return m_role && m_role->hidden();
}

Extent Surface::size() const
{
    return m_size;
}

Box Surface::bounds() const
{
    if (!m_content) {
        return {};
    }
    Box all = Box::of(0, 0, m_size.width, m_size.height);
    for (const Surface *other : m_stack) {
        if (other != this) {
            const auto *child = static_cast<const Child *>(other->m_role);
            const Box box = other->bounds();
            if (!box.empty()) {
                all = all.joined({box.left + child->x(), box.top + child->y(), box.right + child->x(), box.bottom + child->y()});
            }
        }
    }
    return all;
}

void Surface::setOrigin(int64_t x, int64_t y)
{
    if (x == m_originX && y == m_originY) {
        return;
    }
    m_originX = x;
    m_originY = y;
    sendOrigin();
    for (Surface *other : m_stack) {
        if (other != this) {
            static_cast<Child *>(other->m_role)->place();
        }
    }
}

void Surface::sendOrigin()
{
    const float scale = m_client.bridge().xscale(m_client.wayland());
    kdp::transaction::set_property(m_client.change(), m_client.transaction(), m_picture, placeX, static_cast<float>(-m_originX) / scale);
    kdp::transaction::set_property(m_client.change(), m_client.transaction(), m_picture, placeY, static_cast<float>(-m_originY) / scale);
}

int64_t Surface::originX() const
{
    return m_originX;
}

int64_t Surface::originY() const
{
    return m_originY;
}

void Surface::prefer(float scale)
{
    if (scale == m_preferred) {
        return;
    }
    m_preferred = scale;
    if (wl_resource_get_version(m_resource) >= WL_SURFACE_PREFERRED_BUFFER_SCALE_SINCE_VERSION) {
        wl_surface_send_preferred_buffer_scale(m_resource, static_cast<int32_t>(std::ceil(scale)));
    }
    if (fraction) {
        fraction->prefer(scale);
    }
    for (Surface *other : m_stack) {
        if (other != this) {
            other->prefer(scale);
        }
    }
}

void Surface::preferTurn(uint32_t turn)
{
    if (turn == m_preferredTurn) {
        return;
    }
    m_preferredTurn = turn;
    if (wl_resource_get_version(m_resource) >= WL_SURFACE_PREFERRED_BUFFER_TRANSFORM_SINCE_VERSION) {
        wl_surface_send_preferred_buffer_transform(m_resource, turn);
    }
}

void Surface::setScreens(const Whereabouts &screens)
{
    const Whereabouts before = std::exchange(m_screens, screens);
    const Screens &known = m_client.bridge().screens();
    for (const uint32_t name : before.all) {
        if (!screens.on(name)) {
            known.sendLeave(m_resource, name);
        }
    }
    for (const uint32_t name : screens.all) {
        if (!before.on(name)) {
            known.sendEnter(m_resource, name);
        }
    }
    if (screens.home) {
        preferTurn(known.turn(screens.home));
    }
    for (Surface *other : m_stack) {
        if (other != this) {
            other->setScreens(screens);
        }
    }
}

void Surface::leaveScreen(uint32_t name)
{
    if (std::erase(m_screens.all, name)) {
        m_client.bridge().screens().sendLeave(m_resource, name);
    }
}

const Whereabouts &Surface::screens() const
{
    return m_screens;
}

void Surface::followPointer()
{
    if (const Surface *under = m_client.seat().under()) {
        prefer(under->preferred());
        setScreens(under->screens());
    } else if (const Output *output = m_client.bridge().screens().main()) {
        setScreens({output->screen().name, output->screen().name, {output->screen().name}});
    }
}

float Surface::preferred() const
{
    return m_preferred;
}

const std::vector<Surface *> &Surface::nextOrCurrent() const
{
    return m_stackPending ? *m_stackPending : m_stackCached ? *m_stackCached : m_stack;
}

std::vector<Surface *> &Surface::nextStack()
{
    if (!m_stackPending) {
        m_stackPending = nextOrCurrent();
    }
    return *m_stackPending;
}

void Surface::addChild(Surface &child)
{
    nextStack().push_back(&child);
}

void Surface::dropChild(Surface &child)
{
    std::erase(m_stack, &child);
    if (m_stackCached) {
        std::erase(*m_stackCached, &child);
    }
    if (m_stackPending) {
        std::erase(*m_stackPending, &child);
    }
}
}
