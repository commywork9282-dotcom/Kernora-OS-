// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kengine
{
namespace
{
constexpr float cornerReach = 15;
constexpr float cornerCrossing = 2000;
constexpr uint32_t borderSides[] = {TopEdge, TopEdge | RightEdge, RightEdge, RightEdge | BottomEdge,
                                    BottomEdge, BottomEdge | LeftEdge, LeftEdge, LeftEdge | TopEdge};

Point edgeDirection(uint32_t sides)
{
    return {sides & LeftEdge ? 1.f : sides & RightEdge ? -1.f : 0.f,
            sides & TopEdge ? 1.f : sides & BottomEdge ? -1.f : 0.f};
}
}

void Desktop::setDesktopEdges(uint32_t mode, bool wrap, Nanoseconds delay, Nanoseconds cooldown, uint32_t pushback)
{
    m_desktopEdgeMode = mode;
    m_desktopEdgeWrap = wrap;
    m_edgeDelay = delay;
    m_edgeCooldown = cooldown;
    m_edgePushback = static_cast<float>(pushback);
    for (auto &edge : m_screenEdges) {
        edge.pressure = {};
    }
}

bool Desktop::setScreenEdges(DeskWatcher &watcher, uint32_t pointer, uint32_t touch, uint32_t drag, bool fullscreen, uint32_t offset)
{
    if (m_edgeWatcher && m_edgeWatcher != &watcher) {
        return false;
    }
    m_edgeWatcher = &watcher;
    const uint32_t changed = (m_pointerEdges ^ pointer) | (m_dragEdges ^ drag);
    if (m_edgesOnFullscreen != fullscreen || m_cornerOffset != offset) {
        m_cornerOffset = offset;
        arrangeScreenEdges();
    } else {
        for (auto &edge : m_screenEdges) {
            if (changed & (1u << edge.border)) {
                edge.pressure = {};
            }
        }
    }
    if (m_panelSwipe && m_panelSwipe->segment && m_touchEdges != touch) {
        m_panelSwipe->segment.reset();
    }
    m_pointerEdges = pointer;
    m_touchEdges = touch;
    m_dragEdges = drag;
    m_edgesOnFullscreen = fullscreen;
    return true;
}

void Desktop::clearScreenEdges(const DeskWatcher &watcher)
{
    if (m_edgeWatcher == &watcher) {
        setScreenEdges(*m_edgeWatcher, 0, 0, 0, false, 40);
        m_edgeWatcher = nullptr;
    }
}

void Desktop::arrangeScreenEdges()
{
    m_screenEdges.clear();
    if (m_panelSwipe) {
        m_panelSwipe->segment.reset();
    }
    const float offset = static_cast<float>(m_cornerOffset);
    for (const auto &[id, screen] : m_screens) {
        const Rect area = screen.area;
        uint32_t sides = allEdges;
        for (const auto &[otherId, other] : m_screens) {
            if (id == otherId) {
                continue;
            }
            const Rect neighbour = other.area;
            if (neighbour == area && otherId < id) {
                sides = 0;
                break;
            }
            if (area.y < neighbour.bottom() && area.bottom() > neighbour.y) {
                if (neighbour.x < area.x && neighbour.right() >= area.x) {
                    sides &= ~LeftEdge;
                }
                if (neighbour.right() > area.right() && neighbour.x <= area.right()) {
                    sides &= ~RightEdge;
                }
            }
            if (area.x < neighbour.right() && area.right() > neighbour.x) {
                if (neighbour.y < area.y && neighbour.bottom() >= area.y) {
                    sides &= ~TopEdge;
                }
                if (neighbour.bottom() > area.bottom() && neighbour.y <= area.bottom()) {
                    sides &= ~BottomEdge;
                }
            }
        }

        const float pixel = 1 / screen.scale;
        const float right = area.right() - pixel;
        const float bottom = area.bottom() - pixel;
        for (uint32_t border = 0; border < std::size(borderSides); ++border) {
            const uint32_t edge = borderSides[border];
            if ((sides & edge) != edge) {
                continue;
            }
            Rect pointer{edge & RightEdge ? right : area.x, edge & BottomEdge ? bottom : area.y, pixel, pixel};
            Rect touch;
            if (border % 2 == 0) {
                if (edge == TopEdge || edge == BottomEdge) {
                    pointer.x += sides & LeftEdge ? offset : 0;
                    pointer.width = area.right() - pointer.x - (sides & RightEdge ? offset : 0);
                    if (pointer.width <= offset) {
                        continue;
                    }
                    const float depth = std::min(8.f, area.height);
                    touch = {pointer.x, edge == TopEdge ? area.y : area.bottom() - depth, pointer.width, depth};
                } else {
                    pointer.y += sides & TopEdge ? offset : 0;
                    pointer.height = area.bottom() - pointer.y - (sides & BottomEdge ? offset : 0);
                    if (pointer.height <= offset) {
                        continue;
                    }
                    const float depth = std::min(8.f, area.width);
                    touch = {edge == LeftEdge ? area.x : area.right() - depth, pointer.y, depth, pointer.height};
                }
            }
            m_screenEdges.push_back({id, border, pointer, touch, {}});
        }
    }
}

float Desktop::crossingAt(Point at, const Rect &area) const
{
    if (m_grab && !m_grab->finger) {
        return 1.5f * m_manners.crossing;
    }
    const float across = std::min(at.x - area.x, area.right() - at.x);
    const float along = std::min(at.y - area.y, area.bottom() - at.y);
    if (m_manners.cornersHold && across + along <= cornerReach) {
        return cornerCrossing;
    }
    const auto depth = static_cast<float>(m_cornerOffset);
    const bool guarded = std::ranges::any_of(m_screenEdges, [&](const ScreenEdge &edge) {
        const uint32_t sides = borderSides[edge.border];
        const Rect &line = edge.pointer;
        const Rect zone{sides & RightEdge ? line.right() - depth : line.x, sides & BottomEdge ? line.bottom() - depth : line.y,
                        sides & (LeftEdge | RightEdge) ? depth : line.width, sides & (TopEdge | BottomEdge) ? depth : line.height};
        return zone.contains(at);
    });
    return guarded ? 2 * m_manners.crossing : m_manners.crossing;
}

Point Desktop::holdBack(Point to)
{
    const Screen *here = screenAt(m_pointer);
    const Screen *there = screenAt(to);
    if (!here || here == there) {
        m_crossed = {};
        return to;
    }
    const Rect &area = here->area;
    const Point kept{std::clamp(to.x, area.x, area.right() - 1 / here->scale), std::clamp(to.y, area.y, area.bottom() - 1 / here->scale)};
    const float needed = crossingAt(kept, area);
    if (std::exchange(m_crossing, needed) != needed) {
        m_crossed = {};
    }
    m_crossed.x += to.x - kept.x;
    m_crossed.y += to.y - kept.y;
    const float walked = std::hypot(m_crossed.x, m_crossed.y);
    if (walked <= needed) {
        return kept;
    }
    const float rest = 1 - needed / walked;
    const Point over = std::exchange(m_crossed, {});
    const Point landed{kept.x + over.x * rest, kept.y + over.y * rest};
    return screenAt(landed) ? landed : m_pointer;
}

Point Desktop::screenEdge(Nanoseconds time, Point at)
{
    const bool moving = m_grab && !m_grab->edges && !m_grab->finger;
    if (locked() || m_picking || m_constrainedPointer || (m_grab && !moving)
        || (!moving && !m_drag.active() && !m_buttons.empty())) {
        return at;
    }
    ScreenEdge *hit = nullptr;
    for (auto &edge : m_screenEdges) {
        if (edge.pointer.contains(at) && !hit) {
            hit = &edge;
        } else {
            edge.pressure.leave(at);
        }
    }
    const Point shown = panelEdge(time, at);
    if (!hit || (!m_edgesOnFullscreen && edgeBlocked(hit->pointer))) {
        return shown;
    }

    const uint32_t sides = borderSides[hit->border];
    const bool corner = hit->border % 2;
    const bool everywhere = m_desktopEdgeMode == 2;
    const bool reserved = (m_drag.active() && !everywhere ? m_dragEdges : m_pointerEdges) & (1u << hit->border);
    const bool switching = moving ? m_desktopEdgeMode != 0 : everywhere && !corner;
    const auto target = switching || (everywhere && !reserved) ? desktopAcross(sides) : std::nullopt;
    if (!target && !reserved) {
        return shown;
    }

    const auto contact = hit->pressure.press(time, at, m_edgeDelay, m_edgeCooldown, m_edgePushback == 0);
    if (contact == EdgePressure::Wait) {
        return shown;
    }
    if (contact == EdgePressure::Trigger) {
        if (target) {
            return crossDesktop(at, sides, *target, moving);
        }
        if (moving || switching) {
            return shown;
        }
        m_edgeWatcher->screenEdge(hit->border, false);
    }
    const Screen &screen = m_screens.at(hit->output);
    const auto direction = edgeDirection(sides);
    return {std::clamp(at.x + direction.x * m_edgePushback, screen.area.x, screen.area.right() - 1 / screen.scale),
            std::clamp(at.y + direction.y * m_edgePushback, screen.area.y, screen.area.bottom() - 1 / screen.scale)};
}

std::optional<size_t> Desktop::desktopAcross(uint32_t sides) const
{
    if (m_desktops.size() < 2) {
        return std::nullopt;
    }
    const Point direction = edgeDirection(sides);
    const int count = static_cast<int>(m_desktops.size());
    const int rows = static_cast<int>(m_desktopRows);
    const int columns = (count + rows - 1) / rows;
    const int index = static_cast<int>(std::ranges::find(m_desktops, m_currentDesktop, &VirtualDesktopInfo::id) - m_desktops.begin());
    const auto step = [this](int coordinate, int offset, int extent) {
        const int next = coordinate + offset;
        return m_desktopEdgeWrap ? (next + extent) % extent : std::clamp(next, 0, extent - 1);
    };
    const int column = step(index % columns, -static_cast<int>(direction.x), std::min(columns, count - index / columns * columns));
    const int row = step(index / columns, -static_cast<int>(direction.y), (count - 1 - column) / columns + 1);
    const int target = row * columns + column;
    return target == index ? std::nullopt : std::optional<size_t>(target);
}

Point Desktop::crossDesktop(Point at, uint32_t sides, size_t target, bool moving)
{
    const auto current = std::ranges::find(m_desktops, m_currentDesktop, &VirtualDesktopInfo::id) - m_desktops.begin();
    const auto columns = (m_desktops.size() + m_desktopRows - 1) / m_desktopRows;
    const bool horizontal = target % columns != static_cast<size_t>(current) % columns;
    const bool vertical = target / columns != static_cast<size_t>(current) / columns;
    const std::string &destination = m_desktops[target].id;
    if (moving) {
        moveAlong(m_grab->window, destination);
    }
    switchDesktop(destination);

    const Rect all = layout();
    const Point opposite{!horizontal ? at.x : sides & LeftEdge ? all.right() - 3 : all.x + 2,
                         !vertical ? at.y : sides & TopEdge ? all.bottom() - 3 : all.y + 2};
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
        const auto direction = edgeDirection(panel.edge);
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
        m_panelSwipe->segment.reset();
        return false;
    }
    if (locked() || m_picking || m_grab || m_drag.active() || m_fingerPlaces.size() != 1) {
        return false;
    }
    const Screen &screen = *screenNear(point);
    const Rect &area = screen.area;
    const float pixel = 1 / screen.scale;
    point = {std::clamp(point.x, area.x, area.right() - pixel), std::clamp(point.y, area.y, area.bottom() - pixel)};
    for (size_t index = 0; index < m_screenEdges.size(); ++index) {
        const auto &edge = m_screenEdges[index];
        if (edge.output == screen.name && (m_touchEdges & (1u << edge.border)) && edge.touch.contains(point)
            && (m_edgesOnFullscreen || !edgeBlocked(edge.touch))) {
            m_panelSwipe = PanelSwipe{0, borderSides[edge.border], finger, point, 44 / screen.scale, index};
            return true;
        }
    }
    for (const auto &[id, edge] : m_panelEdges) {
        const auto segment = panelSegment(id, edge.edge);
        if (segment && segment->screen == &screen && segment->border.contains(point) && !edgeBlocked(segment->border)) {
            m_panelSwipe = PanelSwipe{id, edge.edge, finger, point, 44 / screen.scale, std::nullopt};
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
    if (!point || locked() || m_grab || m_picking || m_drag.active()) {
        return true;
    }
    const auto direction = edgeDirection(swipe.edge);
    const float dx = point->x - swipe.origin.x;
    const float dy = point->y - swipe.origin.y;
    const float distance = dx * direction.x + dy * direction.y;
    const float sideways = dx * direction.y + dy * direction.x;
    if (distance < swipe.distance || distance <= std::abs(sideways)) {
        return true;
    }
    if (swipe.segment) {
        const auto &edge = m_screenEdges[*swipe.segment];
        if (m_edgesOnFullscreen || !edgeBlocked(edge.touch)) {
            m_edgeWatcher->screenEdge(edge.border, true);
        }
    } else if (swipe.window) {
        const auto segment = panelSegment(swipe.window, swipe.edge);
        if (segment && !edgeBlocked(segment->border)) {
            setScreenEdge(swipe.window, 0);
        }
    }
    return true;
}
}
