// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sync.h"

#include <linux-drm-syncobj-v1-server.h>

namespace bridge
{
namespace
{
using Held = std::shared_ptr<const Timeline>;

const struct wp_linux_drm_syncobj_surface_v1_interface surfaceCalls = {
    .destroy = letGo,
    .set_acquire_point = on<&Sync::set_acquire_point>,
    .set_release_point = on<&Sync::set_release_point>,
};

const struct wp_linux_drm_syncobj_timeline_v1_interface timelineCalls = {
    .destroy = letGo,
};

void getSurface(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *target)
{
    auto *surface = from<Surface>(target);
    if (surface->sync) {
        wl_resource_post_error(manager, WP_LINUX_DRM_SYNCOBJ_MANAGER_V1_ERROR_SURFACE_EXISTS, "the surface has a synchronization object");
        return;
    }
    if (Sync *sync = make<Sync>(client, wp_linux_drm_syncobj_surface_v1_interface, &surfaceCalls, wl_resource_get_version(manager), id, *surface, *from<Timelines>(manager))) {
        surface->sync = sync->link();
    }
}

void importTimeline(wl_client *client, wl_resource *manager, uint32_t id, int32_t file)
{
    Held timeline = from<Timelines>(manager)->import(kdp::UniqueFd(file));
    if (!timeline) {
        wl_resource_post_error(manager, WP_LINUX_DRM_SYNCOBJ_MANAGER_V1_ERROR_INVALID_TIMELINE, "the timeline cannot be used");
        return;
    }
    if (wl_resource *resource = makePlain(client, wp_linux_drm_syncobj_timeline_v1_interface, &timelineCalls, wl_resource_get_version(manager), id, nullptr, discard<Held>)) {
        wl_resource_set_user_data(resource, new Held(std::move(timeline)));
    }
}

const struct wp_linux_drm_syncobj_manager_v1_interface managerCalls = {
    .destroy = letGo,
    .get_surface = getSurface,
    .import_timeline = importTimeline,
};

struct Offer {
    wl_listener end{};
    std::unique_ptr<Timelines> timelines;
};
}

void Sync::announce(wl_display *display, std::unique_ptr<Timelines> timelines)
{
    auto *offer = new Offer;
    offer->timelines = std::move(timelines);
    offer->end.notify = [](wl_listener *listener, void *) {
        delete reinterpret_cast<Offer *>(listener);
    };
    wl_display_add_destroy_listener(display, &offer->end);
    wl_global_create(display, &wp_linux_drm_syncobj_manager_v1_interface, 1, offer->timelines.get(), [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, wp_linux_drm_syncobj_manager_v1_interface, &managerCalls, static_cast<int>(version), id, data);
    });
}

Sync::Sync(wl_resource *resource, Surface &surface, const Timelines &timelines)
    : Linked(this)
    , m_resource(resource)
    , m_surface(surface.link())
    , m_timelines(timelines)
{
}

Sync::~Sync()
{
    if (m_surface) {
        m_surface->pending().ready = {};
        m_surface->pending().last = {};
    }
}

void Sync::set(Point State::*which, wl_resource *timeline, uint32_t high, uint32_t low)
{
    if (!m_surface) {
        wl_resource_post_error(m_resource, WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_SURFACE, "the surface is gone");
        return;
    }
    m_surface->pending().*which = {*from<Held>(timeline), uint64_t{high} << 32 | low};
}

void Sync::set_acquire_point(wl_resource *timeline, uint32_t high, uint32_t low)
{
    set(&State::ready, timeline, high, low);
}

void Sync::set_release_point(wl_resource *timeline, uint32_t high, uint32_t low)
{
    set(&State::last, timeline, high, low);
}

bool Sync::accept(State &state)
{
    const Image *image = state.image ? state.image->get() : nullptr;
    const auto refuse = [this](uint32_t code, const char *why) {
        wl_resource_post_error(m_resource, code, "%s", why);
        return false;
    };
    if (!image && !state.ready.timeline && !state.last.timeline) {
        return true;
    }
    if (!image) {
        return refuse(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_BUFFER, "points without a buffer");
    }
    if (!m_timelines.takes(*image)) {
        return refuse(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_UNSUPPORTED_BUFFER, "only a dma-buf can have points");
    }
    if (!state.ready.timeline) {
        return refuse(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_ACQUIRE_POINT, "no acquire point");
    }
    if (!state.last.timeline) {
        return refuse(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_RELEASE_POINT, "no release point");
    }
    if (state.ready.timeline == state.last.timeline && state.ready.number >= state.last.number) {
        return refuse(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_CONFLICTING_POINTS, "the acquire point comes after the release point");
    }
    state.use = std::make_unique<LastUse>(std::exchange(state.last, {}));
    return true;
}
}
