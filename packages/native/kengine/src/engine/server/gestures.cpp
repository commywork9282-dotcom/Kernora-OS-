// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <algorithm>
#include <cmath>

namespace kengine
{
namespace
{
constexpr float directionDistance = 8;
constexpr float swipeDistance = 200;

GestureDirection directionOf(Point delta)
{
    if (std::abs(delta.x) > std::abs(delta.y)) {
        return delta.x < 0 ? GestureDirection::Left : GestureDirection::Right;
    }
    return delta.y < 0 ? GestureDirection::Up : GestureDirection::Down;
}

float distanceIn(Point delta, GestureDirection direction)
{
    switch (direction) {
    case GestureDirection::Left: return -delta.x;
    case GestureDirection::Right: return delta.x;
    case GestureDirection::Up: return -delta.y;
    case GestureDirection::Down: return delta.y;
    case GestureDirection::None: return 0;
    }
    return 0;
}
}

void Desktop::sendPointerGesture(const Gesture &event)
{
    const LayerId layer = m_pointerGesture->layer;
    if (layer && m_under && m_under->layer == layer) {
        if (WindowOwner *owner = ownerOf(*m_under)) {
            owner->pointerGesture(serial(), layer, event);
        }
    }
}

void Desktop::sendWorkspaceSwipe(GesturePhase phase)
{
    for (DeskWatcher *watcher : m_watchers) {
        watcher->workspaceSwipe(phase, m_pointerGesture->fingers, m_pointerGesture->direction, m_pointerGesture->progress);
    }
}

void Desktop::cancelPointerGesture(Nanoseconds time)
{
    if (!m_pointerGesture) {
        return;
    }
    if (m_pointerGesture->direction != GestureDirection::None) {
        sendWorkspaceSwipe(GesturePhase::Cancel);
    } else {
        sendPointerGesture({time, m_pointerGesture->kind, GesturePhase::Cancel, m_pointerGesture->fingers});
    }
    m_pointerGesture.reset();
}

void Desktop::pointerGesture(const Gesture &event)
{
    if (!m_pointerSessionActive || pointerHeld() || m_grab || m_drag.active()) {
        cancelPointerGesture(event.time);
        return;
    }
    if (event.phase == GesturePhase::Begin) {
        if (event.fingers == 0 || event.fingers > 32) {
            return;
        }
        cancelPointerGesture(event.time);
        const LayerId layer = m_under ? m_under->layer : 0;
        m_pointerGesture = PointerGesture{event.kind, event.fingers, layer};
        sendPointerGesture(event);
        return;
    }
    if (!m_pointerGesture || m_pointerGesture->kind != event.kind || m_pointerGesture->fingers != event.fingers) {
        return;
    }
    auto &gesture = *m_pointerGesture;
    if (gesture.layer && (!m_under || gesture.layer != m_under->layer)) {
        cancelPointerGesture(event.time);
        return;
    }
    if (event.phase == GesturePhase::Update) {
        if (event.kind == GestureKind::Hold || !std::isfinite(event.delta.x) || !std::isfinite(event.delta.y)
            || !std::isfinite(event.scale) || !std::isfinite(event.angle) || event.scale <= 0) {
            return;
        }
        if (gesture.direction != GestureDirection::None && shortcutsBlocked()) {
            cancelPointerGesture(event.time);
            return;
        }
        if (event.kind == GestureKind::Swipe && (event.fingers == 3 || event.fingers == 4) && m_desktops.size() > 1 && !shortcutsBlocked()
            && std::ranges::any_of(m_watchers, &DeskWatcher::wantsWorkspaceSwipes)) {
            gesture.total.x = std::clamp(gesture.total.x + event.delta.x, -10000.0f, 10000.0f);
            gesture.total.y = std::clamp(gesture.total.y + event.delta.y, -10000.0f, 10000.0f);
            if (gesture.direction == GestureDirection::None &&
                std::max(std::abs(gesture.total.x), std::abs(gesture.total.y)) >= directionDistance) {
                sendPointerGesture({event.time, event.kind, GesturePhase::Cancel, event.fingers});
                gesture.direction = directionOf(gesture.total);
                gesture.layer = 0;
                sendWorkspaceSwipe(GesturePhase::Begin);
            }
        }
        if (gesture.direction != GestureDirection::None) {
            gesture.progress = std::clamp(distanceIn(gesture.total, gesture.direction) / swipeDistance, 0.0f, 1.0f);
            sendWorkspaceSwipe(GesturePhase::Update);
        } else {
            sendPointerGesture(event);
        }
        return;
    }
    if (gesture.direction != GestureDirection::None) {
        sendWorkspaceSwipe(shortcutsBlocked() ? GesturePhase::Cancel : event.phase);
    } else {
        sendPointerGesture(event);
    }
    m_pointerGesture.reset();
}
}
