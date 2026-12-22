// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pointer_extensions.h"

#include "bridge.h"
#include "connection.h"
#include "seat.h"
#include "surface.h"
#include "pointer-constraints-unstable-v1-server.h"
#include "relative-pointer-unstable-v1-server.h"

#include <algorithm>
#include <array>
#include <span>

namespace bridge
{
namespace
{
constexpr size_t mostRegions = 1024;
constexpr size_t mostPointerObjects = 128;

const struct zwp_relative_pointer_v1_interface relativeCalls = {.destroy = letGo};
const struct zwp_locked_pointer_v1_interface lockCalls = {
    .destroy = letGo,
    .set_cursor_position_hint = on<&PointerConstraint::setHint>,
    .set_region = on<&PointerConstraint::setRegion>,
};
const struct zwp_confined_pointer_v1_interface confineCalls = {
    .destroy = letGo,
    .set_region = on<&PointerConstraint::setRegion>,
};

template<bool Lock>
void constrain(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surfaceResource, wl_resource *pointer,
               wl_resource *region, uint32_t lifetime)
{
    if (lifetime != ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_ONESHOT && lifetime != ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT) {
        wl_resource_post_error(manager, WL_DISPLAY_ERROR_INVALID_METHOD, "invalid constraint lifetime");
        return;
    }
    Surface &surface = *from<Surface>(surfaceResource);
    if (surface.constraint) {
        wl_resource_post_error(manager, ZWP_POINTER_CONSTRAINTS_V1_ERROR_ALREADY_CONSTRAINED, "surface already constrained");
        return;
    }
    Seat &seat = *from<Seat>(pointer);
    const uint32_t number = seat.nextConstraint();
    if (!number) {
        wl_client_post_no_memory(client);
        return;
    }
    const wl_interface &interface = Lock ? zwp_locked_pointer_v1_interface : zwp_confined_pointer_v1_interface;
    const void *calls = Lock ? static_cast<const void *>(&lockCalls) : static_cast<const void *>(&confineCalls);
    make<PointerConstraint>(client, interface, calls, 1, id, surface, number, Lock, lifetime, region);
}

const struct zwp_pointer_constraints_v1_interface constraintCalls = {
    .destroy = letGo,
    .lock_pointer = constrain<true>,
    .confine_pointer = constrain<false>,
};

const struct zwp_relative_pointer_manager_v1_interface relativeManagerCalls = {
    .destroy = letGo,
    .get_relative_pointer = [](wl_client *client, wl_resource *, uint32_t id, wl_resource *pointer) {
        Seat &seat = *from<Seat>(pointer);
        if (!seat.canAddRelative()) {
            wl_client_post_no_memory(client);
            return;
        }
        auto *resource = makePlain(client, zwp_relative_pointer_v1_interface, &relativeCalls, 1, id, &seat,
                                   [](wl_resource *gone) { from<Seat>(gone)->forgetRelative(gone); });
        if (resource) {
            seat.addRelative(resource);
        }
    },
};
}

void announcePointerExtensions(wl_display *display)
{
    wl_global_create(display, &zwp_pointer_constraints_v1_interface, 1, nullptr,
                     [](wl_client *client, void *, uint32_t, uint32_t id) {
                         makePlain(client, zwp_pointer_constraints_v1_interface, &constraintCalls, 1, id);
                     });
    wl_global_create(display, &zwp_relative_pointer_manager_v1_interface, 1, nullptr,
                     [](wl_client *client, void *, uint32_t, uint32_t id) {
                         makePlain(client, zwp_relative_pointer_manager_v1_interface, &relativeManagerCalls, 1, id);
                     });
}

uint32_t Seat::nextConstraint()
{
    return m_constraints.size() < mostPointerObjects && m_lastConstraint < UINT32_MAX ? ++m_lastConstraint : 0;
}

void Seat::addConstraint(uint32_t number, PointerConstraint &constraint)
{
    m_constraints.emplace(number, &constraint);
}

void Seat::forgetConstraint(uint32_t number)
{
    m_constraints.erase(number);
}

void Seat::pointer_constraint(uint32_t number, uint32_t active)
{
    if (const auto entry = m_constraints.find(number); entry != m_constraints.end()) {
        entry->second->state(active != 0);
    }
}

bool Seat::canAddRelative() const
{
    return m_relativePointers.size() < mostPointerObjects;
}

void Seat::addRelative(wl_resource *resource)
{
    m_relativePointers.push_back(resource);
}

void Seat::forgetRelative(wl_resource *resource)
{
    std::erase(m_relativePointers, resource);
}

void Seat::relative_motion(uint64_t microseconds, float dx, float dy, float rawX, float rawY)
{
    if (!m_under || !m_under->surface) {
        return;
    }
    finishFrames();
    const double scale = m_client.bridge().xscale(m_client.wayland());
    const auto fixed = [scale](float value) {
        return wl_fixed_from_double(std::clamp(value * scale, -8388608.0, 8388607.99609375));
    };
    for (wl_resource *pointer : m_relativePointers) {
        zwp_relative_pointer_v1_send_relative_motion(pointer, microseconds >> 32, microseconds & UINT32_MAX,
                                                    fixed(dx), fixed(dy), fixed(rawX), fixed(rawY));
    }
}

PointerConstraint::PointerConstraint(wl_resource *resource, Surface &surface, uint32_t number, bool lock, uint32_t lifetime, wl_resource *region)
    : m_resource(resource)
    , m_surface(surface.link())
    , m_number(number)
    , m_lock(lock)
    , m_persistent(lifetime == ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT)
    , m_region(copyRegion(region))
{
    surface.constraint = this;
    Client &client = surface.client();
    client.seat().addConstraint(number, *this);
    const auto rects = rectangles();
    kdp::seat::constrain_pointer(client.channel(), client.seat().id(), surface.picture(), number, lock ? 1 : 2, lifetime, std::as_bytes(std::span(rects)));
}

PointerConstraint::~PointerConstraint()
{
    Client &client = Client::of(m_resource);
    client.seat().forgetConstraint(m_number);
    if (m_surface && m_surface->constraint == this) {
        m_surface->constraint = nullptr;
        kdp::seat::unconstrain_pointer(client.channel(), client.seat().id(), m_surface->picture(), m_number);
    }
}

PointerConstraint::Area PointerConstraint::copyRegion(wl_resource *region)
{
    const Region *shape = from<Region>(region);
    return shape ? Area(shape->boxes()) : std::nullopt;
}

void PointerConstraint::setRegion(wl_resource *region)
{
    if (m_surface && !m_defunct) {
        m_pendingRegion.emplace(copyRegion(region));
    }
}

void PointerConstraint::setHint(wl_fixed_t x, wl_fixed_t y)
{
    if (m_surface && !m_defunct) {
        m_pendingHint = {x, y};
    }
}

void PointerConstraint::cache()
{
    if (m_pendingRegion) {
        m_cachedRegion = std::exchange(m_pendingRegion, std::nullopt);
    }
    if (m_pendingHint) {
        m_cachedHint = std::exchange(m_pendingHint, std::nullopt);
    }
}

void PointerConstraint::apply(bool geometryChanged, bool commitCached)
{
    if (m_defunct || (!geometryChanged && !m_cachedRegion && !m_cachedHint)) {
        return;
    }
    if (commitCached && m_cachedRegion) {
        m_region = std::move(*m_cachedRegion);
        m_cachedRegion.reset();
    }
    if (commitCached && m_cachedHint) {
        m_hint = std::exchange(m_cachedHint, std::nullopt);
    }
    Client &client = m_surface->client();
    const double scale = client.bridge().xscale(client.wayland());
    const auto rects = rectangles();
    const auto [x, y] = m_hint.value_or(Hint{});
    const Extent size = m_surface->size();
    const float localX = wl_fixed_to_double(x);
    const float localY = wl_fixed_to_double(y);
    const bool validHint = m_hint && localX >= 0 && localY >= 0 && localX < size.width && localY < size.height;
    kdp::transaction::update_pointer_constraint(client.change(), client.transaction(), m_surface->picture(), m_number, std::as_bytes(std::span(rects)),
                                                validHint, validHint ? localX / scale : 0, validHint ? localY / scale : 0);
}

std::vector<float> PointerConstraint::rectangles() const
{
    if (!m_surface) {
        return {};
    }
    const Extent size = m_surface->size();
    const std::array full{Box::of(0, 0, size.width, size.height)};
    const auto &input = m_surface->inputRegion();
    const std::span<const Box> inputs = input ? std::span<const Box>(*input) : std::span<const Box>(full);
    const std::span<const Box> requested = m_region ? std::span<const Box>(*m_region) : std::span<const Box>(full);
    const double scale = m_surface->client().bridge().xscale(m_surface->client().wayland());
    std::vector<float> rects;
    for (const Box &limit : requested) {
        const Box local = limit.cut(full.front());
        if (local.empty()) {
            continue;
        }
        for (const Box &shape : inputs) {
            const Box box = local.cut(shape);
            if (box.empty()) {
                continue;
            }
            if (rects.size() == mostRegions * 4) {
                wl_resource_post_no_memory(m_resource);
                return {};
            }
            rects.insert(rects.end(), {static_cast<float>(box.left / scale), static_cast<float>(box.top / scale),
                                       static_cast<float>(box.width() / scale), static_cast<float>(box.height() / scale)});
        }
    }
    return rects;
}

void PointerConstraint::state(bool active)
{
    if (m_defunct) {
        return;
    }
    if (active) {
        if (m_lock) {
            zwp_locked_pointer_v1_send_locked(m_resource);
        } else {
            zwp_confined_pointer_v1_send_confined(m_resource);
        }
        return;
    }
    if (m_lock) {
        zwp_locked_pointer_v1_send_unlocked(m_resource);
    } else {
        zwp_confined_pointer_v1_send_unconfined(m_resource);
    }
    if (!m_persistent) {
        m_defunct = true;
        if (m_surface && m_surface->constraint == this) {
            m_surface->constraint = nullptr;
        }
    }
}
}
