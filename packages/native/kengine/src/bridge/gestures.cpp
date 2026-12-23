// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "seat.h"
#include "bridge.h"
#include "surface.h"

#include <pointer-gestures-unstable-v1-server.h>

#include <algorithm>

namespace bridge
{
namespace
{
constexpr uint32_t swipe = 1;
constexpr uint32_t pinch = 2;
constexpr uint32_t hold = 3;
constexpr uint32_t begin = 1;
constexpr uint32_t update = 2;
constexpr uint32_t cancel = 4;
constexpr size_t mostGestures = 128;

const struct zwp_pointer_gesture_swipe_v1_interface swipeCalls = {.destroy = letGo};
const struct zwp_pointer_gesture_pinch_v1_interface pinchCalls = {.destroy = letGo};
const struct zwp_pointer_gesture_hold_v1_interface holdCalls = {.destroy = letGo};

template<uint32_t Kind>
void getGesture(wl_client *, wl_resource *manager, uint32_t id, wl_resource *pointer)
{
    from<Seat>(pointer)->addGesture(manager, pointer, id, Kind);
}

wl_fixed_t fixed(double value)
{
    constexpr double limit = INT32_MAX / 256.0;
    return wl_fixed_from_double(std::clamp<double>(value, -limit, limit));
}

void endGesture(wl_resource *resource, uint32_t kind, uint32_t serial, uint32_t time, bool cancelled)
{
    if (kind == swipe) {
        zwp_pointer_gesture_swipe_v1_send_end(resource, serial, time, cancelled);
    } else if (kind == pinch) {
        zwp_pointer_gesture_pinch_v1_send_end(resource, serial, time, cancelled);
    } else {
        zwp_pointer_gesture_hold_v1_send_end(resource, serial, time, cancelled);
    }
}
}

void Seat::announceGestures(wl_display *display)
{
    static const struct zwp_pointer_gestures_v1_interface calls = {
        .get_swipe_gesture = getGesture<swipe>,
        .get_pinch_gesture = getGesture<pinch>,
        .release = letGo,
        .get_hold_gesture = getGesture<hold>,
    };
    wl_global_create(display, &zwp_pointer_gestures_v1_interface, 3, nullptr,
                     [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zwp_pointer_gestures_v1_interface, &calls, static_cast<int>(version), id);
    });
}

void Seat::addGesture(wl_resource *manager, wl_resource *pointer, uint32_t id, uint32_t kind)
{
    if (m_gestures.size() >= mostGestures) {
        wl_resource_post_no_memory(manager);
        return;
    }
    const wl_interface &interface = kind == swipe ? zwp_pointer_gesture_swipe_v1_interface
        : kind == pinch ? zwp_pointer_gesture_pinch_v1_interface : zwp_pointer_gesture_hold_v1_interface;
    const void *calls = kind == swipe ? static_cast<const void *>(&swipeCalls)
        : kind == pinch ? static_cast<const void *>(&pinchCalls) : static_cast<const void *>(&holdCalls);
    const int version = std::min(interface.version, wl_resource_get_version(manager));
    const auto forgetGesture = [](wl_resource *resource) {
        from<Seat>(resource)->m_gestures.erase(resource);
    };
    if (wl_resource *resource = makePlain(m_client.wayland(), interface, calls, version, id, this, forgetGesture)) {
        m_gestures.emplace(resource, GestureResource{pointer, kind});
    }
}

void Seat::cancelGestures(uint32_t serial, wl_resource *pointer)
{
    for (auto &[resource, gesture] : m_gestures) {
        if ((!pointer || pointer == gesture.pointer) && gesture.active) {
            endGesture(resource, gesture.kind, serial, m_gestureTime, true);
            gesture.active = false;
        }
        if (pointer && pointer == gesture.pointer) {
            gesture.pointer = nullptr;
        }
    }
}

void Seat::pointer_gesture(uint32_t serial, uint64_t time, uint32_t layer, uint32_t kind, uint32_t phase,
                           uint32_t fingers, float dx, float dy, float scale, float angle)
{
    finishFrames();
    m_gestureTime = static_cast<uint32_t>(time / 1000000);
    const auto surface = byPicture(layer);
    if (phase == begin) {
        cancelGestures(serial);
        if (!surface || !m_under || !m_under->surface || m_under->surface->resource() != surface->resource()) {
            return;
        }
    }
    for (auto &[resource, gesture] : m_gestures) {
        if (gesture.kind != kind || !gesture.pointer) {
            continue;
        }
        if (phase == begin) {
            if (kind == swipe) {
                zwp_pointer_gesture_swipe_v1_send_begin(resource, serial, m_gestureTime, surface->resource(), fingers);
            } else if (kind == pinch) {
                zwp_pointer_gesture_pinch_v1_send_begin(resource, serial, m_gestureTime, surface->resource(), fingers);
            } else {
                zwp_pointer_gesture_hold_v1_send_begin(resource, serial, m_gestureTime, surface->resource(), fingers);
            }
            gesture.active = true;
        } else if (gesture.active) {
            if (phase != update) {
                endGesture(resource, kind, serial, m_gestureTime, phase == cancel);
                gesture.active = false;
                continue;
            }
            const double factor = m_client.bridge().xscale(m_client.wayland());
            if (kind == swipe) {
                zwp_pointer_gesture_swipe_v1_send_update(resource, m_gestureTime, fixed(dx * factor), fixed(dy * factor));
            } else if (kind == pinch) {
                zwp_pointer_gesture_pinch_v1_send_update(resource, m_gestureTime, fixed(dx * factor), fixed(dy * factor), fixed(scale), fixed(angle));
            }
        }
    }
}
}
