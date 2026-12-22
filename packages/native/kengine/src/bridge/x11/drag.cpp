// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drag.h"

#include "../bridge.h"
#include "../seat.h"
#include "../text.h"
#include "selection.h"
#include "surface.h"
#include "window.h"

#include <algorithm>
#include <cmath>

namespace bridge::x11
{
namespace
{
constexpr uint32_t version = 5;
constexpr uint32_t copy = 1;
constexpr uint32_t move = 2;
constexpr uint32_t ask = 4;
constexpr uint32_t actionsMask = copy | move | ask;
constexpr uint32_t timeout = 10000;
constexpr std::string_view plain = "text/plain";
constexpr std::string_view utf8 = "text/plain;charset=utf-8";

std::span<const xcb_atom_t> atoms(const void *data, size_t limit)
{
    const auto *reply = static_cast<const xcb_get_property_reply_t *>(data);
    if (!reply || reply->type != XCB_ATOM_ATOM || reply->format != 32 || reply->bytes_after || reply->value_len > limit) {
        return {};
    }
    return {static_cast<const xcb_atom_t *>(xcb_get_property_value(reply)), reply->value_len};
}

uint32_t coord(float value)
{
    return static_cast<uint16_t>(std::lround(std::clamp(value, -32768.f, 32767.f)));
}
}

Xdnd::Xdnd(Manager &manager, Selections &selections)
    : m_manager(manager)
    , m_selections(selections)
    , m_proxy(xcb_generate_id(manager.connection()))
    , m_timer(wl_event_loop_add_timer(manager.client().bridge().loop(), timedOut, this))
    , m_sourceTimer(wl_event_loop_add_timer(manager.client().bridge().loop(), sourceTimedOut, this))
{
    const uint32_t overrideRedirect = 1;
    auto *xcb = manager.connection();
    xcb_create_window(xcb, XCB_COPY_FROM_PARENT, m_proxy, manager.root(), 0, 0, 32767, 32767, 0,
                      XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, XCB_CW_OVERRIDE_REDIRECT, &overrideRedirect);
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_proxy, manager.atom(Atom::XdndAware), XCB_ATOM_ATOM, 32, 1, &version);
}

Xdnd::~Xdnd()
{
    if (m_timer) {
        wl_event_source_remove(m_timer);
    }
    if (m_sourceTimer) {
        wl_event_source_remove(m_sourceTimer);
    }
    if (m_manager.alive()) {
        seat().forget(*this);
    }
}

Drag &Xdnd::seat()
{
    return m_manager.client().seat().drag();
}

bool Xdnd::ownsWindow(xcb_window_t window) const
{
    return window == m_proxy;
}

uint32_t Xdnd::actionOf(xcb_atom_t atom) const
{
    if (atom == m_manager.atom(Atom::XdndActionCopy)) {
        return copy;
    }
    if (atom == m_manager.atom(Atom::XdndActionMove)) {
        return move;
    }
    if (atom == m_manager.atom(Atom::XdndActionAsk)) {
        return ask;
    }
    return 0;
}

xcb_atom_t Xdnd::atomOf(uint32_t action) const
{
    switch (action) {
    case copy: return m_manager.atom(Atom::XdndActionCopy);
    case move: return m_manager.atom(Atom::XdndActionMove);
    case ask: return m_manager.atom(Atom::XdndActionAsk);
    default: return XCB_ATOM_NONE;
    }
}

void Xdnd::send(xcb_window_t to, Atom type, const std::array<uint32_t, 5> &words, xcb_window_t logical)
{
    xcb_client_message_event_t event{};
    event.response_type = XCB_CLIENT_MESSAGE;
    event.format = 32;
    event.window = logical ? logical : to;
    event.type = m_manager.atom(type);
    std::ranges::copy(words, event.data.data32);
    xcb_send_event(m_manager.connection(), 0, to, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&event));
    xcb_flush(m_manager.connection());
}

void Xdnd::owner(xcb_window_t xid, xcb_timestamp_t)
{
    if (m_fromX.owner == xid) {
        return;
    }
    if (m_fromX.started) {
        seat().forget(*this);
    }
    finishIncoming();
    m_fromX = {};
    if (!xid || !m_manager.buttonSerial() || !m_manager.focusedX() || !m_sourceTimer) {
        return;
    }
    m_fromX.owner = xid;
    m_fromX.origin = m_manager.focusedX();
    m_fromX.serial = m_manager.buttonSerial();
    auto *xcb = m_manager.connection();
    const auto actions = xcb_get_property(xcb, 0, xid, m_manager.atom(Atom::XdndActionList), XCB_ATOM_ATOM, 0, 16);
    m_manager.await(actions.sequence, [this, xid](const void *data) {
        if (m_fromX.owner != xid) {
            return;
        }
        uint32_t mask = 0;
        for (const xcb_atom_t atom : atoms(data, 16)) {
            mask |= actionOf(atom);
        }
        m_fromX.allowed = mask ? mask : actionsMask;
    });
    const auto typeList = xcb_get_property(xcb, 0, xid, m_manager.atom(Atom::XdndTypeList), XCB_ATOM_ATOM, 0, 256);
    m_manager.await(typeList.sequence, [this, xid](const void *data) {
        if (m_fromX.owner == xid) {
            const auto listed = atoms(data, 256);
            if (listed.empty()) {
                loaded(xid);
                m_selections.dragTargets();
            } else {
                types(xid, listed);
            }
        }
    });
}

void Xdnd::types(xcb_window_t owner, std::span<const xcb_atom_t> listed)
{
    if (m_fromX.owner != owner) {
        return;
    }
    auto *xcb = m_manager.connection();
    for (xcb_atom_t atom : listed.first(std::min<size_t>(listed.size(), 128))) {
        if (atom == m_manager.atom(Atom::TARGETS) || atom == m_manager.atom(Atom::TIMESTAMP) || !atom) {
            continue;
        }
        if (atom == XCB_ATOM_STRING || atom == m_manager.atom(Atom::UTF8_STRING)) {
            const bool unicode = atom != XCB_ATOM_STRING;
            m_fromX.types.try_emplace(std::string(unicode ? utf8 : "text/plain;charset=iso-8859-1"), atom);
            if (unicode || !m_fromX.types.contains(plain)) {
                m_fromX.types.insert_or_assign(std::string(plain), atom);
            }
            continue;
        }
        const auto request = xcb_get_atom_name(xcb, atom);
        m_manager.await(request.sequence, [this, owner, atom](const void *data) {
            if (m_fromX.owner != owner || !data) {
                return;
            }
            const auto *reply = static_cast<const xcb_get_atom_name_reply_t *>(data);
            const std::string_view name(xcb_get_atom_name_name(reply), xcb_get_atom_name_name_length(reply));
            if (!name.empty() && name.size() <= 255 && name.find('\n') == name.npos && readable(name)) {
                m_fromX.types.try_emplace(std::string(name), atom);
            }
        });
    }
    const auto barrier = xcb_get_input_focus(xcb);
    m_manager.await(barrier.sequence, [this, owner](const void *) { loaded(owner); });
    xcb_flush(xcb);
}

void Xdnd::loaded(xcb_window_t owner)
{
    if (m_fromX.owner != owner) {
        return;
    }
    const auto *window = m_manager.find(m_fromX.origin);
    if (!window || !window->surface() || (!m_fromX.started && m_manager.buttonSerial() != m_fromX.serial)) {
        return;
    }
    std::vector<std::string> types;
    std::string list;
    for (const auto &[name, atom] : m_fromX.types) {
        if (list.size() + name.size() + 1 > 32768 || types.size() == 256) {
            break;
        }
        if (!list.empty()) {
            list += '\n';
        }
        list += name;
        types.push_back(name);
    }
    if (m_fromX.started) {
        seat().updateX11(*this, m_fromX.allowed, list);
    } else {
        m_fromX.started = seat().start(this, m_fromX.serial, window->surface()->surface(), nullptr, m_fromX.allowed, types, true);
    }
}

void Xdnd::enter(uint32_t offer, Window &window, float x, float y, uint32_t allowed, std::string_view types)
{
    clearOffer(false);
    if (!m_timer || !allowed) {
        seat().finishX11(offer, false);
        return;
    }
    auto &pending = m_toX.emplace();
    pending.offer = offer;
    pending.target = window.xid();
    pending.x = x;
    pending.y = y;
    pending.allowed = allowed;
    const auto proxyAtom = m_manager.atom(Atom::XdndProxy);
    auto *xcb = m_manager.connection();
    const auto proxyQuery = xcb_get_property(xcb, 0, window.xid(), proxyAtom, XCB_ATOM_WINDOW, 0, 1);
    m_manager.await(proxyQuery.sequence, [this, offer, proxyAtom](const void *data) {
        if (!m_toX || m_toX->offer != offer) {
            return;
        }
        const auto windowOf = [](const void *property) -> xcb_window_t {
            const auto *reply = static_cast<const xcb_get_property_reply_t *>(property);
            return reply && reply->type == XCB_ATOM_WINDOW && reply->format == 32 && reply->value_len == 1 && !reply->bytes_after
                ? *static_cast<const xcb_window_t *>(xcb_get_property_value(reply)) : static_cast<xcb_window_t>(XCB_WINDOW_NONE);
        };
        const auto proxy = windowOf(data);
        if (!proxy || proxy == m_toX->target) {
            checkAware(offer, m_toX->target);
            return;
        }
        const auto self = xcb_get_property(m_manager.connection(), 0, proxy, proxyAtom, XCB_ATOM_WINDOW, 0, 1);
        m_manager.await(self.sequence, [this, offer, proxy, windowOf](const void *property) {
            if (m_toX && m_toX->offer == offer) {
                checkAware(offer, windowOf(property) == proxy ? proxy : m_toX->target);
            }
        });
    });
    while (!types.empty()) {
        const size_t length = std::min(types.find('\n'), types.size());
        const std::string_view name = types.substr(0, length);
        if (!name.empty()) {
            const auto request = xcb_intern_atom(m_manager.connection(), 0, name.size(), name.data());
            m_manager.await(request.sequence, [this, offer, mime = std::string(name)](const void *data) {
                if (m_toX && m_toX->offer == offer && data) {
                    m_toX->types.emplace(static_cast<const xcb_intern_atom_reply_t *>(data)->atom, mime);
                    if (mime == utf8) {
                        m_toX->types.insert_or_assign(m_manager.atom(Atom::UTF8_STRING), mime);
                    } else if (mime == plain) {
                        m_toX->types.try_emplace(m_manager.atom(Atom::UTF8_STRING), mime);
                    }
                }
            });
        }
        types.remove_prefix(std::min(length + 1, types.size()));
    }
    const auto barrier = xcb_get_input_focus(m_manager.connection());
    m_manager.await(barrier.sequence, [this, offer](const void *) {
        if (m_toX && m_toX->offer == offer) {
            m_toX->typesReady = true;
            activateOffer(offer);
        }
    });
    xcb_flush(m_manager.connection());
}

void Xdnd::checkAware(uint32_t offer, xcb_window_t receiver)
{
    const auto request = xcb_get_property(m_manager.connection(), 0, receiver, m_manager.atom(Atom::XdndAware), XCB_ATOM_ATOM, 0, 1);
    m_manager.await(request.sequence, [this, offer, receiver](const void *data) {
        if (m_toX && m_toX->offer == offer) {
            const auto supported = atoms(data, 1);
            if (!supported.empty() && supported[0] >= 3) {
                m_toX->version = std::min(version, supported[0]);
                m_toX->receiver = receiver;
            }
            m_toX->targetReady = true;
            activateOffer(offer);
        }
    });
}

void Xdnd::activateOffer(uint32_t offer)
{
    if (!m_toX || m_toX->offer != offer || !m_toX->typesReady || !m_toX->targetReady) {
        return;
    }
    Outgoing &out = *m_toX;
    if (!out.version || out.types.empty()) {
        clearOffer(false);
        return;
    }
    const auto support = m_manager.support();
    std::vector<xcb_atom_t> names;
    for (const auto &[atom, mime] : out.types) {
        names.push_back(atom);
    }
    const bool more = names.size() > 3;
    if (more) {
        xcb_change_property(m_manager.connection(), XCB_PROP_MODE_REPLACE, support, m_manager.atom(Atom::XdndTypeList), XCB_ATOM_ATOM, 32,
                            names.size(), names.data());
    }
    names.resize(std::max<size_t>(3, names.size()));
    m_selections.dragClaim(offer, out.types);
    out.entered = true;
    send(out.receiver, Atom::XdndEnter, {support, (out.version << 24) | more, names[0], names[1], names[2]}, out.target);
    sendPosition();
}

void Xdnd::motion(float x, float y)
{
    if (m_toX && !m_toX->dropped) {
        m_toX->x = x;
        m_toX->y = y;
        sendPosition();
    }
}

void Xdnd::sendPosition()
{
    if (!m_toX || !m_toX->entered || m_toX->dropped) {
        return;
    }
    const auto &out = *m_toX;
    const auto *window = m_manager.find(out.target);
    if (!window) {
        clearOffer(false);
        return;
    }
    const float scale = m_manager.scale();
    const uint32_t xy = (coord(window->x() + out.x * scale) << 16) | coord(window->y() + out.y * scale);
    const uint32_t action = out.action ? out.action : out.allowed & (~out.allowed + 1);
    send(out.receiver, Atom::XdndPosition, {m_manager.support(), 0, xy, m_manager.timestamp(), atomOf(action)}, out.target);
}

void Xdnd::leave()
{
    if (m_toX && !m_toX->dropped) {
        clearOffer(false);
    }
}

void Xdnd::clearOffer(bool success)
{
    if (!m_toX) {
        return;
    }
    const Outgoing out = *std::exchange(m_toX, std::nullopt);
    if (!out.dropped && out.entered) {
        send(out.receiver, Atom::XdndLeave, {m_manager.support(), 0, 0, 0, 0}, out.target);
    }
    m_selections.dragClear(out.offer);
    seat().finishX11(out.offer, success);
    if (m_timer) {
        wl_event_source_timer_update(m_timer, 0);
    }
}

void Xdnd::drop(uint32_t offer)
{
    if (m_toX && m_toX->offer == offer && m_toX->entered) {
        m_toX->dropped = true;
        send(m_toX->receiver, Atom::XdndDrop, {m_manager.support(), 0, m_manager.timestamp(), 0, 0}, m_toX->target);
        wl_event_source_timer_update(m_timer, timeout);
    }
}

void Xdnd::chosen(uint32_t offer, uint32_t action)
{
    if (m_toX && m_toX->offer == offer && m_toX->action != action) {
        m_toX->action = action;
        sendPosition();
    }
}

void Xdnd::proxy(bool shown)
{
    if (std::exchange(m_proxyShown, shown) != shown) {
        if (shown) {
            xcb_map_window(m_manager.connection(), m_proxy);
            const uint32_t above = XCB_STACK_MODE_ABOVE;
            xcb_configure_window(m_manager.connection(), m_proxy, XCB_CONFIG_WINDOW_STACK_MODE, &above);
        } else {
            xcb_unmap_window(m_manager.connection(), m_proxy);
        }
        xcb_flush(m_manager.connection());
    }
}

void Xdnd::target(std::string_view type)
{
    m_fromX.accepted = !type.empty();
    status();
}

void Xdnd::action(uint32_t action)
{
    m_fromX.action = action;
    status();
}

void Xdnd::position(float, float, bool foreign)
{
    proxy(foreign);
}

void Xdnd::transfer(std::string_view type, kdp::UniqueFd to)
{
    if (const auto found = m_fromX.types.find(type); found != m_fromX.types.end()) {
        m_selections.dragRead(found->second, std::move(to), m_fromX.dropTime);
    }
}

void Xdnd::performed()
{
    wl_event_source_timer_update(m_sourceTimer, timeout);
}

void Xdnd::ended(bool success)
{
    m_fromX.result = success;
    if (m_fromX.dropped || !success) {
        finishIncoming();
    }
}

void Xdnd::status()
{
    if (m_fromX.sender && m_proxyShown && !m_fromX.dropped) {
        const bool accept = m_fromX.accepted && m_fromX.action;
        send(m_fromX.sender, Atom::XdndStatus, {m_proxy, 2u | accept, 0, 0, accept ? atomOf(m_fromX.action) : static_cast<xcb_atom_t>(XCB_ATOM_NONE)});
    }
}

void Xdnd::finishIncoming()
{
    if (m_fromX.sender && m_fromX.dropped) {
        const bool success = m_fromX.result.value_or(false);
        send(m_fromX.sender, Atom::XdndFinished, {m_proxy, success, success ? atomOf(m_fromX.action) : static_cast<xcb_atom_t>(XCB_ATOM_NONE), 0, 0});
        m_fromX.dropped = false;
        m_fromX.sender = XCB_WINDOW_NONE;
    }
    proxy(false);
    if (m_sourceTimer) {
        wl_event_source_timer_update(m_sourceTimer, 0);
    }
}

bool Xdnd::message(const xcb_client_message_event_t &event)
{
    if (event.format != 32) {
        return false;
    }
    const auto *words = event.data.data32;
    const auto is = [&](Atom atom) { return event.type == m_manager.atom(atom); };
    if (m_toX && event.window == m_manager.support() && (words[0] == m_toX->target || words[0] == m_toX->receiver)) {
        if (is(Atom::XdndStatus) && m_toX->entered && !m_toX->dropped) {
            const uint32_t action = words[1] & 1 ? actionOf(words[4]) & m_toX->allowed : 0;
            seat().acceptX11(m_toX->offer, action ? std::string_view(m_toX->types.begin()->second) : std::string_view{}, action, action);
            return true;
        }
        if (is(Atom::XdndFinished) && m_toX->dropped) {
            const uint32_t action = m_toX->version < 5 ? m_toX->action : actionOf(words[2]);
            const bool success = (m_toX->version < 5 || (words[1] & 1)) && (action & m_toX->allowed & (copy | move));
            if (success && m_toX->action == ask) {
                seat().acceptX11(m_toX->offer, m_toX->types.begin()->second, action, action);
            }
            clearOffer(success);
            return true;
        }
    }
    if (event.window != m_proxy || !m_fromX.started) {
        return false;
    }
    if (is(Atom::XdndEnter) && (words[1] >> 24) >= 3) {
        m_fromX.sender = words[0];
        if (m_fromX.types.empty()) {
            if (words[1] & 1) {
                const auto query = xcb_get_property(m_manager.connection(), 0, words[0], m_manager.atom(Atom::XdndTypeList), XCB_ATOM_ATOM, 0, 256);
                const auto owner = m_fromX.owner;
                m_manager.await(query.sequence, [this, owner](const void *data) { types(owner, atoms(data, 256)); });
            } else {
                types(m_fromX.owner, {words + 2, 3});
            }
        }
        return true;
    }
    if (!m_fromX.sender || words[0] != m_fromX.sender) {
        return false;
    }
    if (is(Atom::XdndPosition)) {
        status();
        return true;
    }
    if (is(Atom::XdndLeave)) {
        m_fromX.sender = XCB_WINDOW_NONE;
        return true;
    }
    if (is(Atom::XdndDrop)) {
        m_fromX.dropTime = words[2];
        m_fromX.dropped = true;
        if (m_fromX.result) {
            finishIncoming();
        }
        return true;
    }
    return false;
}

void Xdnd::gone(xcb_window_t window)
{
    if (m_toX && (m_toX->target == window || m_toX->receiver == window)) {
        clearOffer(false);
    }
    if (m_fromX.origin == window || m_fromX.sender == window || m_fromX.owner == window) {
        seat().forget(*this);
        finishIncoming();
        m_fromX = {};
    }
}

int Xdnd::timedOut(void *data)
{
    static_cast<Xdnd *>(data)->clearOffer(false);
    return 0;
}

int Xdnd::sourceTimedOut(void *data)
{
    auto &drag = *static_cast<Xdnd *>(data);
    drag.seat().forget(drag);
    drag.m_fromX.result = false;
    drag.finishIncoming();
    return 0;
}
}
