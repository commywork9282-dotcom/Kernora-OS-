// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drag.h"

#include "desktop.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kengine
{
namespace
{
constexpr uint32_t copy = 1;
constexpr uint32_t move = 2;
constexpr uint32_t ask = 4;
constexpr uint32_t shift = 1;
constexpr uint32_t control = 4;
constexpr size_t mostDropped = 128;
constexpr uint32_t copyCursor = 12;
constexpr uint32_t moveCursor = 13;
constexpr uint32_t forbiddenCursor = 15;
constexpr uint32_t closedHandCursor = 17;
constexpr Nanoseconds raiseDelay = 1000000000;
constexpr float settledWithin = 10;

bool offers(std::string_view types, std::string_view type)
{
    if (type.empty() || type.find('\n') != type.npos) {
        return false;
    }
    while (!types.empty()) {
        const size_t end = std::min(types.find('\n'), types.size());
        if (types.substr(0, end) == type) {
            return true;
        }
        types.remove_prefix(std::min(end + 1, types.size()));
    }
    return false;
}
}

Drag::Drag(Desktop &desktop)
    : m_desktop(desktop)
{
}

bool Drag::active() const
{
    return m_grab.has_value();
}

std::optional<uint32_t> Drag::cursor() const
{
    if (!m_grab || m_grab->finger || (m_grab->x11 && !m_grab->offer)) {
        return std::nullopt;
    }
    if (!m_grab->accepted) {
        return forbiddenCursor;
    }
    return m_grab->action == copy ? copyCursor : m_grab->action == move ? moveCursor : closedHandCursor;
}

void Drag::showFate(bool accepted, uint32_t action)
{
    m_grab->accepted = accepted;
    m_grab->action = action;
    m_desktop.placeCursor();
    m_desktop.changed();
}

bool Drag::x11() const
{
    return m_grab && m_grab->x11;
}

bool Drag::isIcon(LayerId layer) const
{
    return m_grab && m_grab->icon && m_grab->icon == layer;
}

void Drag::connect(WindowOwner &owner, DragEndpoint &peer)
{
    m_endpoints.emplace(&owner, &peer);
}

DragEndpoint *Drag::endpoint(const WindowOwner *owner) const
{
    const auto found = m_endpoints.find(owner);
    return found == m_endpoints.end() ? nullptr : found->second;
}

void Drag::disconnect(WindowOwner &owner)
{
    if (!m_endpoints.erase(&owner)) {
        return;
    }
    if (m_grab && m_grab->source.owner == &owner) {
        cancel();
    } else if (m_grab && m_grab->offer && m_grab->offer->owner == &owner) {
        resetOffer();
    }
    cancelDropped([&](const Dropped &drop) { return drop.source.owner == &owner || drop.offer.owner == &owner; });
}

bool Drag::start(WindowOwner &owner, uint32_t source, uint32_t serial, LayerId origin, LayerId icon, Point offset,
                 uint32_t actions, std::string_view types, bool x11)
{
    if (!serial || m_grab || m_desktop.m_grab || std::ranges::any_of(m_dropped, [&](const auto &entry) {
            return entry.second.source.owner == &owner && entry.second.source.number == source;
        })) {
        return false;
    }
    const auto matches = [&](const Desktop::Hit &hit) {
        const auto path = m_desktop.m_scene.path(hit.layer);
        return m_desktop.ownerOf(hit) == &owner && !hit.bar && std::ranges::find(path, origin) != path.end();
    };
    const auto button = std::ranges::find_if(m_desktop.m_buttons, [&](const auto &held) { return held.second == serial; });
    const auto finger = std::ranges::find_if(m_desktop.m_fingers, [&](const auto &held) {
        return held.second.second == serial && matches(held.second.first);
    });
    const bool pointer = button != m_desktop.m_buttons.end() && m_desktop.m_under && matches(*m_desktop.m_under);
    if (!pointer && finger == m_desktop.m_fingers.end()) {
        return false;
    }
    Grab &grab = m_grab.emplace();
    m_desktop.releasePointerConstraint(false);
    grab.source = {&owner, source, actions, std::string(types)};
    grab.origin = origin;
    grab.originWindow = pointer ? m_desktop.m_under->window : finger->second.first.window;
    grab.icon = icon;
    grab.x11 = x11;
    grab.offset = offset;
    grab.at = pointer ? m_desktop.m_pointer : m_desktop.m_fingerPlaces.at(finger->first);
    if (pointer) {
        grab.button = button->first;
    } else {
        grab.finger = finger->first;
    }
    if (m_desktop.m_under && !x11) {
        if (WindowOwner *under = m_desktop.ownerOf(*m_desktop.m_under)) {
            under->pointerLeave(m_desktop.serial(), m_desktop.m_under->layer);
        }
        m_desktop.m_under.reset();
    }
    m_desktop.m_grip.reset();
    std::vector<WindowOwner *> touches;
    for (const auto &[id, held] : m_desktop.m_fingers) {
        if (WindowOwner *under = m_desktop.ownerOf(held.first); under && std::ranges::find(touches, under) == touches.end()) {
            touches.push_back(under);
            under->touchCancel();
        }
    }
    m_desktop.m_fingers.clear();
    if (icon) {
        if (!m_iconSpace) {
            m_iconSpace = m_desktop.engineLayer();
            m_desktop.m_scene.showAtTop(m_iconSpace);
            m_desktop.m_scene.apply({SetOrder{m_iconSpace, 999999}}, m_desktop.frameTime());
        }
        m_desktop.m_scene.apply({SetParent{icon, m_iconSpace}}, m_desktop.frameTime());
        placeIcon();
    }
    refresh(m_desktop.frameTime());
    m_desktop.placeCursor();
    return true;
}

bool Drag::owns(const WindowOwner &owner, uint32_t source) const
{
    return m_grab && m_grab->source.owner == &owner && m_grab->source.number == source;
}

void Drag::cancelSource(WindowOwner &owner, uint32_t source)
{
    if (owns(owner, source)) {
        cancel();
    }
    cancelDropped([&](const Dropped &drop) { return drop.source.owner == &owner && drop.source.number == source; });
}

void Drag::updateX11(WindowOwner &owner, uint32_t source, uint32_t actions, std::string_view types)
{
    if (owns(owner, source) && m_grab->x11 && (m_grab->source.actions != actions || m_grab->source.types != types)) {
        resetOffer();
        m_grab->source.actions = actions;
        m_grab->source.types = types;
        refresh(m_desktop.frameTime());
    }
}

void Drag::offset(WindowOwner &owner, uint32_t source, Point offset)
{
    if (owns(owner, source)) {
        m_grab->offset = offset;
        placeIcon();
    }
}

void Drag::attach(WindowOwner &owner, uint32_t source, uint32_t window, Point offset)
{
    if (owns(owner, source)) {
        m_grab->attached = window;
        m_grab->attachedStart.reset();
        m_grab->snap = 0;
        m_desktop.showOutline(0, {});
        if (const auto start = m_desktop.place(window)) {
            m_grab->attachedStart = Point{start->x, start->y};
        }
        m_grab->attachedOffset = offset;
        update(m_desktop.frameTime(), m_grab->at, true);
    }
}

void Drag::placeIcon()
{
    if (!m_grab->icon) {
        return;
    }
    const Point at = m_grab->at;
    const Point offset = m_grab->offset;
    m_desktop.m_scene.apply({SetProperty{m_iconSpace, Property::X, at.x + offset.x},
                             SetProperty{m_iconSpace, Property::Y, at.y + offset.y}}, m_desktop.frameTime());
    m_desktop.changed();
}

Drag::Match Drag::match(const WindowOwner &owner, uint32_t number)
{
    if (const auto found = m_dropped.find(number); found != m_dropped.end() && found->second.offer.owner == &owner) {
        return {&found->second.source, &found->second.offer, true};
    }
    if (m_grab && m_grab->offer && m_grab->offer->number == number && m_grab->offer->owner == &owner) {
        return {&m_grab->source, &*m_grab->offer, false};
    }
    return {};
}

void Drag::accept(WindowOwner &owner, uint32_t offer, std::string_view type)
{
    const Match found = match(owner, offer);
    if (!found.source) {
        return;
    }
    found.offer->accepted = offers(found.source->types, type) ? type : std::string_view{};
    if (!found.dropped) {
        showFate(!found.offer->accepted.empty(), m_grab->action);
    }
    if (auto *peer = endpoint(found.source->owner); peer && found.source->number) {
        peer->target(found.source->number, found.offer->accepted);
    }
}

void Drag::actions(WindowOwner &owner, uint32_t offer, uint32_t mask, uint32_t preferred, bool legacy)
{
    const Match found = match(owner, offer);
    if (found.source && (!found.dropped || found.offer->asked)) {
        found.offer->actions = mask;
        found.offer->preferred = preferred;
        found.offer->legacy = legacy;
        choose(*found.source, *found.offer, found.dropped);
    }
}

void Drag::choose(const Source &source, Offer &offer, bool dropped)
{
    if (!source.number) {
        return;
    }
    const uint32_t available = source.actions & offer.actions;
    if (dropped) {
        const uint32_t selected = offer.preferred & available & (copy | move);
        if (selected) {
            offer.action = selected;
        }
        return;
    }
    const uint32_t modifiers = m_desktop.m_modifiers.depressed & (shift | control);
    const uint32_t override = modifiers == (shift | control) ? ask : modifiers == shift ? move : modifiers == control ? copy : 0;
    const uint32_t selected = available & override ? override : available & offer.preferred ? offer.preferred : available & (~available + 1);
    if (offer.negotiated && offer.action == selected) {
        return;
    }
    offer.negotiated = true;
    offer.action = selected;
    showFate(m_grab->accepted, selected);
    if (auto *peer = endpoint(offer.owner)) {
        peer->offerAction(offer.number, selected);
    }
    if (auto *peer = endpoint(source.owner)) {
        peer->sourceAction(source.number, selected);
    }
}

void Drag::receive(WindowOwner &owner, uint32_t offer, std::string_view type, kdp::UniqueFd to)
{
    const Match found = match(owner, offer);
    if (found.source && found.source->number && offers(found.source->types, type)) {
        if (auto *peer = endpoint(found.source->owner)) {
            peer->transfer(found.source->number, type, std::move(to));
        }
    }
}

bool Drag::finish(WindowOwner &owner, uint32_t offer)
{
    const Match found = match(owner, offer);
    if (!found.source) {
        return true;
    }
    if (!found.dropped || (!found.offer->legacy && found.offer->accepted.empty()) || !(found.offer->action & (copy | move))) {
        return false;
    }
    const auto drop = m_dropped.extract(offer);
    const Source &source = drop.mapped().source;
    if (auto *peer = endpoint(source.owner)) {
        if (drop.mapped().offer.asked) {
            peer->sourceAction(source.number, drop.mapped().offer.action);
        }
        peer->finished(source.number);
    }
    return true;
}

void Drag::discard(WindowOwner &owner, uint32_t offer)
{
    const Match found = match(owner, offer);
    if (found.dropped) {
        cancelDropped([&](const Dropped &drop) { return drop.offer.number == offer; });
    } else if (found.offer) {
        m_grab->rejected = found.offer->layer;
        resetOffer();
    }
}

void Drag::cancelDropped(const auto &matches)
{
    for (auto at = m_dropped.begin(); at != m_dropped.end();) {
        if (!matches(at->second)) {
            ++at;
            continue;
        }
        const Source &source = at->second.source;
        if (auto *peer = endpoint(source.owner)) {
            peer->cancelled(source.number);
        }
        at = m_dropped.erase(at);
    }
}

void Drag::resetOffer()
{
    if (!m_grab->offer) {
        return;
    }
    const auto previous = *std::exchange(m_grab->offer, std::nullopt);
    if (auto *peer = endpoint(previous.owner)) {
        peer->leave();
    }
    const Source &source = m_grab->source;
    if (auto *peer = endpoint(source.owner); peer && source.number) {
        if (!previous.accepted.empty()) {
            peer->target(source.number, {});
        }
        if (previous.action) {
            peer->sourceAction(source.number, 0);
        }
    }
    showFate(m_grab->accepted, 0);
}

void Drag::layerGone(LayerId layer)
{
    if (m_grab && m_grab->origin == layer) {
        cancel();
    } else if (m_grab) {
        if (m_grab->icon == layer) {
            m_grab->icon = 0;
        }
        if (m_grab->offer && m_grab->offer->layer == layer) {
            resetOffer();
        }
    }
    cancelDropped([&](const Dropped &drop) { return drop.offer.layer == layer; });
}

void Drag::windowGone(uint32_t window)
{
    if (m_grab && m_grab->originWindow == window) {
        cancel();
    } else if (m_grab) {
        if (m_grab->attached == window) {
            m_grab->attached = 0;
            m_desktop.showOutline(0, {});
        }
        if (m_grab->offer && m_grab->offer->window == window) {
            resetOffer();
        }
    }
    cancelDropped([&](const Dropped &drop) { return drop.offer.window == window; });
}

uint32_t Drag::nextOffer()
{
    do {
        ++m_lastOffer;
    } while (!m_lastOffer || m_dropped.contains(m_lastOffer));
    return m_lastOffer;
}

void Drag::moveAttached()
{
    Grab &grab = *m_grab;
    const Point at = grab.at;
    m_desktop.moveDragWindow(grab.attached, {at.x - grab.attachedOffset.x, at.y - grab.attachedOffset.y});
    const auto [state, delay] = m_desktop.snapFor(grab.attached, at);
    const auto *screen = m_desktop.screenAt(at);
    const uint32_t name = screen ? screen->name : 0;
    const auto now = m_desktop.frameTime();
    if (grab.snap != state || grab.snapScreen != name) {
        grab.snap = state;
        grab.snapScreen = name;
        grab.snapsAt = now + delay;
        m_desktop.showOutline(0, {});
    }
    if (screen && state) {
        if (now >= grab.snapsAt) {
            const auto place = state & Maximised ? m_desktop.room(name) : m_desktop.tilePlace(*screen, state >> tileShift);
            m_desktop.showOutline(grab.attached, place);
        } else {
            m_desktop.changed();
        }
    }
}

void Drag::follow(uint32_t window)
{
    Grab &grab = *m_grab;
    const Nanoseconds raisesAt = m_desktop.frameTime() + raiseDelay;
    if (window && window != grab.target) {
        m_desktop.giveKeys(window);
        grab.raisesAt = raisesAt;
    }
    if (window && std::abs(grab.at.x - grab.settled.x) + std::abs(grab.at.y - grab.settled.y) > settledWithin) {
        grab.settled = grab.at;
        grab.raisesAt = raisesAt;
    }
    grab.target = window;
}

void Drag::raiseTarget()
{
    m_grab->raisesAt = 0;
    if (Desktop::Window *window = m_desktop.find(m_grab->target)) {
        m_desktop.raise(*window);
        if (Desktop::Window *attached = m_desktop.find(m_grab->attached)) {
            m_desktop.raise(*attached);
        }
        m_desktop.changed();
    }
}

void Drag::update(Nanoseconds time, Point at, bool moved)
{
    Grab &grab = *m_grab;
    grab.at = at;
    if (grab.attached) {
        moveAttached();
    }
    if (moved) {
        placeIcon();
    }
    const auto hit = m_desktop.dropPlace(at, grab.attached);
    if (moved) {
        follow(hit ? hit->window : 0);
    }
    WindowOwner *owner = hit ? m_desktop.ownerOf(*hit) : nullptr;
    DragEndpoint *peer = endpoint(owner);
    if (grab.x11 && moved) {
        if (auto *origin = endpoint(grab.source.owner)) {
            origin->sourcePosition(grab.source.number, at, owner != grab.source.owner);
        }
        if (m_desktop.m_under) {
            grab.source.owner->pointerMotion(time, m_desktop.inside(m_desktop.m_under->layer, at));
        }
    }
    if (hit && grab.rejected == hit->layer) {
        return;
    }
    grab.rejected = 0;
    if (!peer || (grab.x11 && (owner == grab.source.owner || grab.source.types.empty())) || (!grab.source.number && owner != grab.source.owner)) {
        resetOffer();
        return;
    }
    if (!grab.offer || grab.offer->layer != hit->layer) {
        resetOffer();
        Offer offer;
        offer.owner = owner;
        offer.number = nextOffer();
        offer.layer = hit->layer;
        offer.window = hit->window;
        offer.at = hit->at;
        grab.offer = offer;
        showFate(false, 0);
        peer->enter(offer.number, m_desktop.serial(), hit->layer, hit->at, grab.source.number != 0, grab.source.actions, grab.source.types);
    } else if (moved || grab.offer->at.x != hit->at.x || grab.offer->at.y != hit->at.y) {
        grab.offer->at = hit->at;
        peer->motion(time, hit->at);
    }
}

void Drag::refresh(Nanoseconds time)
{
    if (!m_grab) {
        return;
    }
    if (m_grab->raisesAt && m_desktop.frameTime() >= m_grab->raisesAt) {
        raiseTarget();
    } else if (m_grab->raisesAt) {
        m_desktop.changed();
    }
    update(time, m_grab->at, false);
}

void Drag::pointer(Nanoseconds time, Point at)
{
    if (!m_grab->finger) {
        update(time, at, true);
    }
}

void Drag::button(Nanoseconds time, uint32_t button, bool pressed)
{
    if (!pressed && !m_grab->finger) {
        raiseTarget();
        m_grab->target = 0;
    }
    if (!pressed && m_grab->button == button && !m_grab->finger) {
        if (m_grab->x11) {
            m_grab->source.owner->pointerButton(m_desktop.serial(), time, button, false);
        }
        end(time, true);
    }
}

void Drag::touch(Nanoseconds time, int32_t finger, Point at)
{
    if (m_grab->finger == finger) {
        update(time, at, true);
    }
}

void Drag::lift(Nanoseconds time, int32_t finger)
{
    if (m_grab->finger == finger) {
        raiseTarget();
        end(time, true);
    }
}

void Drag::touchCancelled()
{
    if (m_grab && m_grab->finger) {
        cancel();
    }
}

void Drag::modifiers()
{
    if (m_grab && m_grab->offer) {
        choose(m_grab->source, *m_grab->offer, false);
    }
}

void Drag::cancel()
{
    if (m_grab) {
        end(m_desktop.frameTime(), false);
    }
}

void Drag::end(Nanoseconds time, bool drop)
{
    Grab grab = *std::exchange(m_grab, std::nullopt);
    if (grab.icon) {
        m_desktop.m_scene.apply({SetParent{grab.icon, std::nullopt}}, time);
    }
    auto *source = endpoint(grab.source.owner);
    auto *target = grab.offer ? endpoint(grab.offer->owner) : nullptr;
    const bool delivered = drop && target && source
        && (!grab.source.number || (m_dropped.size() < mostDropped && grab.offer->action
                                    && (grab.offer->legacy || !grab.offer->accepted.empty())));
    if (delivered) {
        const uint32_t offer = grab.offer->number;
        target->drop(offer);
        if (grab.source.number) {
            source->performed(grab.source.number);
            grab.offer->asked = grab.offer->action == ask;
            m_dropped.emplace(offer, Dropped{std::move(grab.source), std::move(*grab.offer)});
        } else {
            source->finished(0);
        }
    } else if (source) {
        if (drop && grab.source.number) {
            source->performed(grab.source.number);
        }
        source->cancelled(grab.source.number);
    }
    if (target) {
        target->leave();
    }
    if (grab.attached) {
        if (drop && grab.snap && m_desktop.frameTime() >= grab.snapsAt) {
            m_desktop.finishDragWindow(grab.attached, grab.at, grab.snap);
        } else if (!drop && grab.attachedStart) {
            m_desktop.moveDragWindow(grab.attached, *grab.attachedStart);
        }
        m_desktop.touchWindow(grab.attached);
        m_desktop.showOutline(0, {});
    }
    if (!grab.x11 || drop) {
        m_desktop.m_buttons.clear();
    }
    m_desktop.dropCursor();
    m_desktop.refreshPointer(time);
    m_desktop.changed();
}
}
