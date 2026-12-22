// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <algorithm>
#include <utility>

namespace kengine
{
bool PointerArea::contains(Point point) const
{
    return std::ranges::any_of(region, [point](Rect rect) { return rect.contains(point); });
}

bool Desktop::constrainPointer(WindowOwner &owner, PointerArea area, bool lock, bool persistent)
{
    const auto [entry, inserted] = m_pointerConstraints.try_emplace(area.layer, PointerConstraint{&owner, std::move(area), lock, persistent});
    if (inserted) {
        updatePointerConstraint();
    }
    return inserted;
}

void Desktop::unconstrainPointer(WindowOwner &owner, LayerId layer, uint32_t number)
{
    const auto entry = m_pointerConstraints.find(layer);
    if (entry == m_pointerConstraints.end() || entry->second.owner != &owner || entry->second.area.number != number) {
        return;
    }
    if (layer == m_constrainedPointer) {
        releasePointerConstraint(true);
    }
    m_pointerConstraints.erase(layer);
    refreshPointer(frameTime());
    changed();
}

void Desktop::updatePointerArea(WindowOwner &owner, PointerArea area)
{
    const auto entry = m_pointerConstraints.find(area.layer);
    if (entry != m_pointerConstraints.end() && entry->second.owner == &owner && entry->second.area.number == area.number) {
        entry->second.area = std::move(area);
    }
}

void Desktop::clearPointerConstraints(WindowOwner &owner)
{
    const auto active = m_pointerConstraints.find(m_constrainedPointer);
    if (active != m_pointerConstraints.end() && active->second.owner == &owner) {
        releasePointerConstraint(false);
    }
    std::erase_if(m_pointerConstraints, [&](const auto &entry) { return entry.second.owner == &owner; });
}

void Desktop::setPointerSessionActive(bool active)
{
    m_pointerSessionActive = active;
    updatePointerConstraint();
}

bool Desktop::inPointerRegion(const PointerArea &area, Point point) const
{
    const auto local = m_scene.inside(area.layer, point, frameTime());
    const auto size = m_scene.size(area.layer, frameTime());
    return local && size && Rect{0, 0, size->width, size->height}.contains(*local) && area.contains(*local);
}

void Desktop::updatePointerConstraint()
{
    const LayerId focused = m_under && !m_under->bar && m_focused && baseOf(m_under->window) == baseOf(m_focused)
        && !locked() && !m_keyHolder && m_pointerSessionActive && !m_grab && !m_drag.active() ? m_under->layer : 0;
    auto entry = m_pointerConstraints.find(focused);
    const LayerId next = focused && entry != m_pointerConstraints.end() && ownerOf(*m_under) == entry->second.owner
        && inPointerRegion(entry->second.area, m_pointer) ? focused : 0;
    if (next == m_constrainedPointer) {
        return;
    }
    releasePointerConstraint(false);
    if (next) {
        m_constrainedPointer = next;
        entry->second.owner->pointerConstraint(entry->second.area.number, true);
    }
}

void Desktop::releasePointerConstraint(bool applyHint)
{
    if (!m_constrainedPointer) {
        return;
    }
    const auto entry = m_pointerConstraints.find(std::exchange(m_constrainedPointer, 0));
    const auto &[owner, area, lock, persistent] = entry->second;
    if (applyHint && lock && area.hint && !locked() && m_pointerSessionActive) {
        const auto bounds = m_scene.bounds(area.layer, frameTime());
        const auto size = m_scene.size(area.layer, frameTime());
        if (bounds && size && Rect{0, 0, size->width, size->height}.contains(*area.hint)) {
            const Point to{bounds->x + area.hint->x * bounds->width / size->width,
                           bounds->y + area.hint->y * bounds->height / size->height};
            const auto surface = hit(to);
            if (screenAt(to) && surface && surface->layer == area.layer) {
                m_pointer = to;
                placeCursor();
            }
        }
    }
    owner->pointerConstraint(area.number, false);
    if (!persistent) {
        m_pointerConstraints.erase(entry);
    }
}

Point Desktop::constrainedDestination(Point to) const
{
    if (!m_constrainedPointer) {
        return to;
    }
    const auto &constraint = m_pointerConstraints.at(m_constrainedPointer);
    if (constraint.lock) {
        return m_pointer;
    }
    for (Point candidate : {to, Point{m_pointer.x, to.y}, Point{to.x, m_pointer.y}}) {
        if (screenAt(candidate) && inPointerRegion(constraint.area, candidate)) {
            return candidate;
        }
    }
    return m_pointer;
}
}
