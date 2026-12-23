// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <utility>

namespace kengine
{
namespace
{
Point inward(uint32_t side)
{
    return {side == LeftEdge ? 1.f : side == RightEdge ? -1.f : 0.f,
            side == TopEdge ? 1.f : side == BottomEdge ? -1.f : 0.f};
}
}

void Desktop::setDesktopEdges(uint32_t mode, bool wrap, Nanoseconds delay, Nanoseconds cooldown, uint32_t pushback)
{
    m_desktopEdgeMode = mode;
    m_desktopEdgeWrap = wrap;
    m_edgeDelay = delay;
    m_edgeCooldown = cooldown;
    m_edgePushback = static_cast<float>(pushback);
    m_desktopEdges = {};
}

Point Desktop::desktopEdge(Nanoseconds time, Point at)
{
    const bool moving = m_grab && !m_grab->edges && !m_grab->finger;
    if (!m_desktopEdgeMode || (m_desktopEdgeMode == 1 && !moving) || locked() || m_picking
        || m_constrainedPointer || (m_grab && !moving) || (!moving && !m_drag.active() && !m_buttons.empty()) || m_desktops.size() <= 1) {
        return at;
    }
    const Screen *screen = screenAt(at);
    if (!screen) {
        return at;
    }
    const Rect area = screen->area;
    const float pixel = 1 / screen->scale;
    const int x = at.x == area.x && !screenAt({at.x - pixel, at.y}) ? -1
                : at.x == area.right() - pixel && !screenAt({area.right(), at.y}) ? 1 : 0;
    const int y = at.y == area.y && !screenAt({at.x, at.y - pixel}) ? -1
                : at.y == area.bottom() - pixel && !screenAt({at.x, area.bottom()}) ? 1 : 0;
    const uint32_t side = (x < 0 ? LeftEdge : x > 0 ? RightEdge : 0u) | (y < 0 ? TopEdge : y > 0 ? BottomEdge : 0u);
    for (uint32_t other = 1; other < m_desktopEdges.size(); ++other) {
        if (other != side) {
            m_desktopEdges[other].leave(at);
        }
    }
    const Rect strip{x > 0 ? area.right() - pixel : area.x, y > 0 ? area.bottom() - pixel : area.y, x ? pixel : area.width, y ? pixel : area.height};
    if (!side || edgeBlocked(strip)) {
        return at;
    }

    const int count = static_cast<int>(m_desktops.size());
    const int rows = static_cast<int>(m_desktopRows);
    const int columns = (count + rows - 1) / rows;
    const int index = static_cast<int>(std::ranges::find(m_desktops, m_currentDesktop, &VirtualDesktopInfo::id) - m_desktops.begin());
    const auto step = [this](int coordinate, int offset, int extent) {
        const int next = coordinate + offset;
        return m_desktopEdgeWrap ? (next + extent) % extent : std::clamp(next, 0, extent - 1);
    };
    const int column = step(index % columns, x, std::min(columns, count - index / columns * columns));
    const int row = step(index / columns, y, (count - 1 - column) / columns + 1);
    const int target = row * columns + column;
    if (target == index) {
        return at;
    }
    const auto contact = m_desktopEdges[side].press(time, at, m_edgeDelay, m_edgeCooldown, m_edgePushback == 0);
    if (contact == EdgePressure::Wait) {
        return at;
    }
    if (contact == EdgePressure::Push) {
        return {std::clamp(at.x - x * m_edgePushback, area.x, area.right() - pixel),
                std::clamp(at.y - y * m_edgePushback, area.y, area.bottom() - pixel)};
    }

    const std::string &destination = m_desktops[target].id;
    if (moving) {
        moveGrabToDesktop(destination);
    }
    switchDesktop(destination);

    Rect layout;
    for (const auto &[name, output] : m_screens) {
        layout = layout.united(output.area);
    }
    const Point opposite{column == index % columns ? at.x : x < 0 ? layout.right() - 3 : layout.x + 2,
                         row == index / columns ? at.y : y < 0 ? layout.bottom() - 3 : layout.y + 2};
    const Screen *landing = screenNear(opposite);
    return {std::clamp(opposite.x, landing->area.x, landing->area.right() - 1 / landing->scale),
            std::clamp(opposite.y, landing->area.y, landing->area.bottom() - 1 / landing->scale)};
}

Point Desktop::panelEdge(Nanoseconds time, Point at)
{
    if (locked() || m_picking || m_grab || m_constrainedPointer || (!m_drag.active() && !m_buttons.empty())) {
        return at;
    }
    for (auto &[id, panel] : m_panelEdges) {
        const auto segment = panelSegment(id, panel.edge);
        if (!segment || edgeBlocked(segment->border) || !segment->border.contains(at)) {
            panel.pressure.leave(at);
            continue;
        }
        if (m_panelEdgeTriggered && time - *m_panelEdgeTriggered < m_edgeCooldown - m_edgeDelay) {
            m_panelEdgeTriggered = time;
            return at;
        }
        const auto contact = panel.pressure.press(time, at, m_edgeDelay, m_edgeCooldown, m_edgePushback == 0);
        if (contact == EdgePressure::Wait) {
            return at;
        }
        const auto direction = inward(panel.edge);
        const auto &area = segment->screen->area;
        const float pixel = 1 / segment->screen->scale;
        const Point pushed{std::clamp(at.x + direction.x * m_edgePushback, area.x, area.right() - pixel),
                           std::clamp(at.y + direction.y * m_edgePushback, area.y, area.bottom() - pixel)};
        if (contact == EdgePressure::Trigger) {
            m_panelEdgeTriggered = time;
            for (auto &[other, edge] : m_panelEdges) {
                edge.pressure.first.reset();
            }
            setScreenEdge(id, 0);
        }
        return pushed;
    }
    return at;
}

bool Desktop::panelTouchDown(int32_t finger, Point point)
{
    if (m_panelSwipe) {
        m_panelSwipe->window = 0;
        return false;
    }
    if (m_panelEdges.empty() || locked() || m_picking || m_grab || m_drag.active() || m_fingerPlaces.size() != 1) {
        return false;
    }
    const Screen &screen = m_screens.begin()->second;
    const Rect &area = screen.area;
    const float pixel = 1 / screen.scale;
    point = {std::clamp(point.x, area.x, area.right() - pixel), std::clamp(point.y, area.y, area.bottom() - pixel)};
    for (const auto &[id, edge] : m_panelEdges) {
        const auto segment = panelSegment(id, edge.edge);
        if (segment && segment->screen == &screen && segment->border.contains(point) && !edgeBlocked(segment->border)) {
            m_panelSwipe = PanelSwipe{id, edge.edge, finger, point, 44 / screen.scale};
            return true;
        }
    }
    return false;
}

bool Desktop::panelTouchUp(int32_t finger, const std::optional<Point> &point)
{
    if (!m_panelSwipe || m_panelSwipe->finger != finger) {
        return false;
    }
    const auto swipe = *std::exchange(m_panelSwipe, std::nullopt);
    if (!swipe.window || !point || locked()) {
        return true;
    }
    const auto segment = panelSegment(swipe.window, swipe.edge);
    const auto direction = inward(swipe.edge);
    const float dx = point->x - swipe.origin.x;
    const float dy = point->y - swipe.origin.y;
    const float distance = dx * direction.x + dy * direction.y;
    const float sideways = dx * direction.y + dy * direction.x;
    if (segment && !edgeBlocked(segment->border) && distance >= swipe.distance && distance > std::abs(sideways)) {
        setScreenEdge(swipe.window, 0);
    }
    return true;
}
}
