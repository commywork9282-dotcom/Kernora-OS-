// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <cmath>

namespace kengine
{
void Desktop::watchTablets(WindowOwner &owner)
{
    if (m_tabletClients.insert(&owner).second) {
        for (const auto &[id, device] : m_tabletDevices) {
            owner.tabletDevice(device);
        }
    }
}

void Desktop::forgetTabletClient(WindowOwner &owner)
{
    m_tabletClients.erase(&owner);
    std::erase_if(m_tabletFocus, [&](const auto &entry) { return !entry.second.mouse && ownerOf(entry.second.hit) == &owner; });
    std::erase_if(m_padFocus, [&](const auto &entry) { return ownerOf(entry.second) == &owner; });
    if (m_cursorTool && !m_tabletFocus.contains(*m_cursorTool)) {
        m_cursorTool.reset();
        placeCursor();
        changed();
    }
}

void Desktop::tabletDevice(const TabletDevice &device)
{
    if (device.id && m_tabletDevices.size() < 64 && m_tabletDevices.emplace(device.id, device).second) {
        for (WindowOwner *owner : m_tabletClients) {
            owner->tabletDevice(device);
        }
    }
}

void Desktop::tabletRemoved(uint32_t device)
{
    if (!m_tabletDevices.contains(device)) {
        return;
    }
    const uint32_t group = m_tabletDevices.at(device).group;
    for (auto it = m_padFocus.begin(); it != m_padFocus.end();) {
        const uint32_t pad = it++->first;
        if (m_tabletDevices.at(pad).group == group) {
            endTabletPad(pad, frameTime());
        }
    }
    for (auto it = m_tabletTools.begin(); it != m_tabletTools.end();) {
        if (it->second.device == device) {
            endTabletTool(it->first, frameTime());
            m_pickingTips.erase(it->first);
            it = m_tabletTools.erase(it);
        } else {
            ++it;
        }
    }
    m_tabletDevices.erase(device);
    for (WindowOwner *owner : m_tabletClients) {
        owner->tabletRemoved(device);
    }
}

void Desktop::tabletTool(const TabletTool &tool)
{
    const auto device = m_tabletDevices.find(tool.device);
    if (tool.id && device != m_tabletDevices.end() && device->second.kind & TabletPenDevice && m_tabletTools.size() < 256) {
        m_tabletTools.try_emplace(tool.id, tool);
    }
}

void Desktop::endTabletTool(uint32_t tool, Nanoseconds time)
{
    auto entry = m_tabletFocus.extract(tool);
    if (!entry) {
        return;
    }
    const TabletFocus &focus = entry.mapped();
    if (m_cursorTool == tool) {
        m_cursorTool.reset();
        placeCursor();
        changed();
    }
    if (focus.mouse) {
        m_tabletMouse.reset();
        if (focus.down) {
            pointerButton(time, BTN_LEFT, false);
        }
        return;
    }
    if (WindowOwner *owner = ownerOf(focus.hit); owner && m_tabletClients.contains(owner)) {
        const uint32_t device = m_tabletTools.at(tool).device;
        owner->tabletInput(serial(), focus.hit.layer, {time, device, tool, TabletPhase::ProximityOut});
    }
}

void Desktop::setTabletCursor(const WindowOwner &owner, uint32_t tool, uint32_t number, std::optional<LayerId> layer, Point hot)
{
    const auto at = m_tabletFocus.find(tool);
    if (at == m_tabletFocus.end() || at->second.mouse || at->second.proximity != number || ownerOf(at->second.hit) != &owner) {
        return;
    }
    at->second.cursor = layer.value_or(0);
    at->second.hot = hot;
    if (m_cursorTool == tool) {
        placeCursor();
        changed();
    }
}

void Desktop::endTabletPad(uint32_t pad, Nanoseconds time)
{
    auto entry = m_padFocus.extract(pad);
    if (entry) {
        const auto &focus = entry.mapped();
        if (WindowOwner *owner = ownerOf(focus); owner && m_tabletClients.contains(owner)) {
            owner->tabletInput(serial(), focus.layer, {time, pad, 0, TabletPhase::PadLeave});
        }
    }
}

void Desktop::resetTablets(Nanoseconds time)
{
    while (!m_tabletFocus.empty()) {
        endTabletTool(m_tabletFocus.begin()->first, time);
    }
    while (!m_padFocus.empty()) {
        endTabletPad(m_padFocus.begin()->first, time);
    }
}

void Desktop::tabletPadInput(const TabletEvent &event, const TabletDevice &device)
{
    const auto target = tabletPadTarget();
    WindowOwner *owner = target ? ownerOf(*target) : nullptr;
    if (!owner || !m_tabletClients.contains(owner)) {
        endTabletPad(device.id, event.time);
        return;
    }
    const auto tablet = std::ranges::find_if(m_tabletDevices, [&](const auto &entry) {
        return entry.second.group == device.group && (entry.second.kind & TabletPenDevice);
    });
    if (tablet == m_tabletDevices.end()) {
        return;
    }
    if (!m_padFocus.contains(device.id)) {
        m_padFocus.emplace(device.id, *target);
        TabletEvent enter = event;
        enter.phase = TabletPhase::PadEnter;
        enter.code = tablet->first;
        owner->tabletInput(serial(), target->layer, enter);
    }
    owner->tabletInput(serial(), target->layer, event);
}

std::optional<std::string_view> Desktop::tabletName(uint32_t device) const
{
    const auto at = m_tabletDevices.find(device);
    return at == m_tabletDevices.end() ? std::nullopt : std::optional<std::string_view>(at->second.name);
}

void Desktop::tabletMapped(uint32_t device, const DeviceMapping &mapping)
{
    if (const auto known = m_tabletDevices.find(device); known != m_tabletDevices.end()) {
        known->second.mapping = mapping;
    }
}

Point Desktop::penPlace(uint32_t device, Point share) const
{
    const auto known = m_tabletDevices.find(device);
    const DeviceMapping mapping = known == m_tabletDevices.end() ? DeviceMapping{} : known->second.mapping;
    const auto along = [](float way, float from, float part, float pixels) {
        return (pixels - 1) * from + std::clamp(way, 0.0f, 1.0f) * std::trunc((pixels - 1) * part);
    };
    if (mapping.wholeDesktop) {
        Rect whole;
        for (const auto &[name, screen] : m_screens) {
            whole = whole.united(screen.area);
        }
        return {whole.x + along(share.x, mapping.area.x, mapping.area.width, whole.width),
                whole.y + along(share.y, mapping.area.y, mapping.area.height, whole.height)};
    }
    const Screen *named = screenNamed(mapping.output);
    const Screen &screen = named ? *named : m_screens.at(m_activeScreen);
    const Rect whole = screen.exact();
    Size pixels{std::round(whole.width * screen.scale), std::round(whole.height * screen.scale)};
    if (sideways(screen.turn)) {
        std::swap(pixels.width, pixels.height);
    }
    return placeOn(screen, {along(share.x, mapping.area.x, mapping.area.width, pixels.width) / pixels.width,
                            along(share.y, mapping.area.y, mapping.area.height, pixels.height) / pixels.height});
}

void Desktop::tabletMouse(Nanoseconds time, uint32_t device, Point point)
{
    if (!m_screens.empty() && std::isfinite(point.x) && std::isfinite(point.y)) {
        m_tabletCursorMode = false;
        movePointer(time, penPlace(device, point));
    }
}

void Desktop::tabletInput(const TabletEvent &event)
{
    const auto device = m_tabletDevices.find(event.device);
    if (!m_pointerSessionActive || device == m_tabletDevices.end()) {
        return;
    }
    setTouching(true);
    if (event.phase == TabletPhase::PadButton || event.phase == TabletPhase::PadRing || event.phase == TabletPhase::PadStrip) {
        if (!m_picking && (device->second.kind & TabletPadDevice)) {
            tabletPadInput(event, device->second);
        }
        return;
    }

    const auto tool = m_tabletTools.find(event.tool);
    if (tool == m_tabletTools.end() || tool->second.device != event.device) {
        return;
    }
    if (event.phase == TabletPhase::ProximityIn || event.phase == TabletPhase::ProximityOut) {
        showPointer(event.phase == TabletPhase::ProximityIn);
    }
    if (event.phase == TabletPhase::ProximityOut) {
        m_pickingTips.erase(event.tool);
        endTabletTool(event.tool, event.time);
        if (m_picking && m_picking->pen) {
            m_picking->pen.reset();
            m_picking->moved = true;
            placeCursor();
            changed();
        }
        return;
    }
    if (m_screens.empty() || !std::isfinite(event.point.x) || !std::isfinite(event.point.y)) {
        return;
    }
    const Point point = penPlace(event.device, event.point);
    if (const Screen *under = event.phase == TabletPhase::Button ? nullptr : screenNear(point)) {
        useScreen(under->name);
    }
    if (m_picking) {
        m_picking->pen = point;
        m_picking->moved = true;
        m_tabletCursorMode = true;
        if (event.phase == TabletPhase::Down) {
            m_pickingTips.insert(event.tool);
        } else if (event.phase == TabletPhase::Up && m_pickingTips.erase(event.tool)) {
            picked(point);
            return;
        }
        placeCursor();
        changed();
        return;
    }
    if (m_pickingTips.contains(event.tool)) {
        if (event.phase == TabletPhase::Up) {
            m_pickingTips.erase(event.tool);
        }
        return;
    }
    const auto target = hit(point);
    auto at = m_tabletFocus.find(event.tool);
    if (at != m_tabletFocus.end() && !at->second.down
        && (at->second.mouse ? target && m_tabletClients.contains(ownerOf(*target)) : !target || at->second.hit.layer != target->layer)) {
        endTabletTool(event.tool, event.time);
        at = m_tabletFocus.end();
    }
    if (at == m_tabletFocus.end()) {
        WindowOwner *owner = target ? ownerOf(*target) : nullptr;
        if (owner && m_tabletClients.contains(owner)) {
            at = m_tabletFocus.emplace(event.tool, TabletFocus{*target}).first;
            owner->tabletTool(tool->second);
            auto enter = event;
            enter.phase = TabletPhase::ProximityIn;
            enter.point = target->at;
            at->second.proximity = serial();
            owner->tabletInput(at->second.proximity, target->layer, enter);
        } else if (!m_tabletMouse && !pointerHeld() && m_buttons.empty()) {
            at = m_tabletFocus.emplace(event.tool, TabletFocus{{}, false, true}).first;
            m_tabletMouse = event.tool;
        } else {
            return;
        }
    }
    auto &focus = at->second;
    focus.point = point;
    m_cursorTool = event.tool;
    m_tabletCursorMode = true;
    if (!focus.mouse) {
        placeCursor();
        changed();
        if (event.phase == TabletPhase::ProximityIn) {
            return;
        }
    }
    if (event.phase == TabletPhase::Down) {
        if (focus.down) {
            return;
        }
        focus.down = true;
        if (!focus.mouse && !pressWindow(focus.hit.window, BTN_LEFT, point, std::nullopt)) {
            focus.down = false;
            return;
        }
    } else if (event.phase == TabletPhase::Up) {
        if (!focus.down) {
            return;
        }
        focus.down = false;
        if (!focus.mouse) {
            letWindowGo(focus.hit.window, BTN_LEFT);
        }
    } else if (event.phase == TabletPhase::Button && !focus.mouse) {
        const uint32_t button = event.code == BTN_STYLUS ? BTN_MIDDLE : BTN_RIGHT;
        if (!event.pressed) {
            letWindowGo(focus.hit.window, button);
        } else if (!pressWindow(focus.hit.window, button, point, std::nullopt)) {
            return;
        }
    }

    if (focus.mouse) {
        movePointer(event.time, point);
        if (event.phase == TabletPhase::Down || event.phase == TabletPhase::Up) {
            pointerButton(event.time, BTN_LEFT, focus.down);
        }
        return;
    }
    if (WindowOwner *owner = ownerOf(focus.hit); owner && m_tabletClients.contains(owner)) {
        auto routed = event;
        routed.point = inside(focus.hit.layer, point);
        owner->tabletInput(serial(), focus.hit.layer, routed);
    }
}
}
