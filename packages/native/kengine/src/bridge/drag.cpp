// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drag.h"

#include "bridge.h"
#include "surface.h"
#include "x11/manager.h"

#include <algorithm>

namespace bridge
{
namespace
{
constexpr uint32_t copy = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
constexpr uint32_t move = WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE;
constexpr uint32_t ask = WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK;
constexpr int32_t furthestOffset = 1 << 20;
}

class DragOffer
{
    friend class Drag;
public:
    DragOffer(wl_resource *resource, Drag &drag, uint32_t number, uint32_t serial)
        : m_resource(resource)
        , m_drag(drag)
        , m_number(number)
        , m_serial(serial)
    {
    }
    ~DragOffer()
    {
        m_drag.m_offers.erase(m_number);
        if (!m_finished && m_live) {
            if (m_dropped && legacy()) {
                kdp::drag::finish(m_drag.m_client.channel(), m_drag.m_id, m_number);
            } else {
                m_drag.discard(m_number);
            }
        }
    }

    void accept(uint32_t serial, const char *type)
    {
        if (usable() && m_live && (m_dropped || serial == m_serial)) {
            m_accepted = type && std::ranges::find(m_types, type) != m_types.end();
            kdp::drag::accept(m_drag.m_client.channel(), m_drag.m_id, m_number, m_accepted ? type : "");
        }
    }
    void receive(const char *type, int32_t fd)
    {
        kdp::UniqueFd to(fd);
        if (usable() && m_live && std::ranges::find(m_types, type) != m_types.end()) {
            kdp::drag::receive(m_drag.m_client.channel(), m_drag.m_id, m_number, type, std::move(to));
        }
    }
    void finish()
    {
        if (m_finished || !m_dropped || !m_accepted || !(m_action & (copy | move))) {
            wl_resource_post_error(m_resource, WL_DATA_OFFER_ERROR_INVALID_FINISH, "drag offer has no successful drop");
        } else {
            m_finished = true;
            kdp::drag::finish(m_drag.m_client.channel(), m_drag.m_id, m_number);
        }
    }
    void setActions(uint32_t actions, uint32_t preferred)
    {
        if (actions & ~(copy | move | ask)) {
            wl_resource_post_error(m_resource, WL_DATA_OFFER_ERROR_INVALID_ACTION_MASK, "invalid drag action mask");
        } else if (preferred & ~actions || (preferred && (preferred & (preferred - 1)))) {
            wl_resource_post_error(m_resource, WL_DATA_OFFER_ERROR_INVALID_ACTION, "invalid preferred drag action");
        } else if (usable() && m_live) {
            if (m_dropped && m_asked) {
                if (!(preferred & m_sourceActions & (copy | move))) {
                    wl_resource_post_error(m_resource, WL_DATA_OFFER_ERROR_INVALID_ACTION, "the source does not support this final action");
                    return;
                }
                m_action = preferred;
            }
            kdp::drag::set_actions(m_drag.m_client.channel(), m_drag.m_id, m_number, actions, preferred, 0);
        }
    }
    void offered(uint32_t actions, std::string_view types)
    {
        while (!types.empty()) {
            const size_t length = std::min(types.find('\n'), types.size());
            if (length) {
                m_types.emplace_back(types.substr(0, length));
                wl_data_offer_send_offer(m_resource, m_types.back().c_str());
            }
            types.remove_prefix(std::min(length + 1, types.size()));
        }
        m_sourceActions = actions;
        if (legacy()) {
            kdp::drag::set_actions(m_drag.m_client.channel(), m_drag.m_id, m_number, copy, copy, 1);
        } else {
            wl_data_offer_send_source_actions(m_resource, actions);
        }
    }
    void dropped()
    {
        m_dropped = true;
        m_asked = m_action == ask;
    }
    void left()
    {
        m_live = m_dropped;
    }
    void action(uint32_t action)
    {
        if (m_dropped) {
            return;
        }
        m_action = action;
        if (!legacy() && m_live && !m_finished) {
            wl_data_offer_send_action(m_resource, action);
        }
    }

private:
    bool usable() const
    {
        if (m_finished) {
            wl_resource_post_error(m_resource, WL_DATA_OFFER_ERROR_INVALID_OFFER, "drag offer has finished");
        }
        return !m_finished;
    }

    bool legacy() const
    {
        return wl_resource_get_version(m_resource) < WL_DATA_OFFER_ACTION_SINCE_VERSION;
    }

    wl_resource *m_resource;
    Drag &m_drag;
    uint32_t m_number;
    uint32_t m_serial;
    std::vector<std::string> m_types;
    uint32_t m_action = 0;
    uint32_t m_sourceActions = 0;
    bool m_asked = false;
    bool m_live = true;
    bool m_dropped = false;
    bool m_accepted = false;
    bool m_finished = false;
};

namespace
{
const struct wl_data_offer_interface offerCalls = {
    .accept = on<&DragOffer::accept>,
    .receive = on<&DragOffer::receive>,
    .destroy = letGo,
    .finish = on<&DragOffer::finish>,
    .set_actions = on<&DragOffer::setActions>,
};
}

Drag::Drag(Client &client)
    : m_client(client)
    , m_id(client.display().allocate_id(kdp::ObjectType::drag))
{
    kdp::connection::get_drag(m_client.channel(), Client::home, m_id);
    client.display().listen(m_id, static_cast<kdp::DragEvents *>(this));
}

Drag::~Drag() = default;

bool Drag::start(DragSource *source, uint32_t serial, Surface &origin, Surface *icon, uint32_t actions, const std::vector<std::string> &types, bool x11)
{
    if (m_active) {
        return false;
    }
    uint32_t number = 0;
    if (source) {
        do {
            ++m_lastSource;
        } while (!m_lastSource || m_sources.contains(m_lastSource));
        number = m_lastSource;
        m_sources.emplace(number, source);
    }
    m_active = number;
    m_icon = icon ? icon->link() : Link<Surface>();
    m_iconX = m_iconY = 0;
    std::string list;
    for (const std::string &type : types) {
        if (!list.empty()) {
            list += '\n';
        }
        list += type;
    }
    m_client.commit({}, false);
    kdp::drag::start(m_client.channel(), m_id, number, serial, origin.node(), icon ? icon->node() : 0, 0, 0, actions, list, x11);
    return true;
}

void Drag::forget(DragSource &source)
{
    const auto found = std::ranges::find_if(m_sources, [&](const auto &entry) { return entry.second == &source; });
    if (found != m_sources.end()) {
        kdp::drag::cancel(m_client.channel(), m_id, found->first);
        m_sources.erase(found);
    }
}

void Drag::addDevice(wl_resource *device)
{
    m_devices.push_back(device);
}

void Drag::removeDevice(wl_resource *device)
{
    std::erase(m_devices, device);
    if (m_device == device) {
        discard(m_under);
        m_device = nullptr;
    }
}

void Drag::shiftIcon(Surface &surface, int32_t x, int32_t y)
{
    if (m_active && m_icon.get() == &surface) {
        m_iconX = std::clamp(m_iconX + std::clamp(x, -furthestOffset, furthestOffset), -furthestOffset, furthestOffset);
        m_iconY = std::clamp(m_iconY + std::clamp(y, -furthestOffset, furthestOffset), -furthestOffset, furthestOffset);
        kdp::drag::offset(m_client.channel(), m_id, *m_active, static_cast<float>(m_iconX), static_cast<float>(m_iconY));
    }
}

bool Drag::sourcing() const
{
    return m_active.has_value();
}

bool Drag::attach(DragSource &source, Surface &surface, int32_t x, int32_t y)
{
    if (!m_active || this->source(*m_active) != &source) {
        return false;
    }
    m_attached = surface.link();
    m_attachedX = x;
    m_attachedY = y;
    windowChanged(surface);
    return true;
}

bool Drag::attached(const Surface &surface) const
{
    return m_attached.get() == &surface;
}

void Drag::windowUnmapped(const Surface &surface)
{
    if (attached(surface)) {
        m_attached = {};
    }
}

void Drag::windowChanged(Surface &surface)
{
    if (m_active && m_attached.get() == &surface) {
        const Role *role = surface.role();
        const uint32_t window = role ? role->window() : 0;
        kdp::drag::attach(m_client.channel(), m_id, *m_active, window, m_attachedX, m_attachedY);
    }
}

void Drag::enter(uint32_t number, uint32_t serial, uint32_t layer, float x, float y, uint32_t sourced, uint32_t actions, std::string_view types)
{
    const auto hit = std::ranges::find_if(m_client.surfaces, [&](const Surface *surface) { return surface->node() == layer; });
    if (hit != m_client.surfaces.end()) {
        const float scale = m_client.bridge().xscale(m_client.wayland());
        m_shiftX = static_cast<float>((*hit)->originX()) / scale;
        m_shiftY = static_cast<float>((*hit)->originY()) / scale;
    }
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland()); xwm && hit != m_client.surfaces.end() && sourced) {
        xwm->dragEnter(number, **hit, x + m_shiftX, y + m_shiftY, actions, types);
        return;
    }
    if (m_devices.empty() || hit == m_client.surfaces.end()) {
        discard(number);
        return;
    }
    m_device = m_devices.back();
    m_under = number;
    wl_resource *resource = nullptr;
    if (sourced) {
        auto *offer = make<DragOffer>(m_client.wayland(), wl_data_offer_interface, &offerCalls, wl_resource_get_version(m_device), 0, *this, number, serial);
        if (!offer) {
            discard(number);
            return;
        }
        resource = offer->m_resource;
        m_offers.emplace(number, offer);
        wl_data_device_send_data_offer(m_device, resource);
        offer->offered(actions, types);
    }
    const float scale = m_client.bridge().xscale(m_client.wayland());
    wl_data_device_send_enter(m_device, serial, (*hit)->resource(), wl_fixed_from_double((x + m_shiftX) * scale), wl_fixed_from_double((y + m_shiftY) * scale), resource);
}

void Drag::motion(uint64_t time, float x, float y)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->dragMotion(x + m_shiftX, y + m_shiftY);
    }
    if (m_device) {
        const float scale = m_client.bridge().xscale(m_client.wayland());
        wl_data_device_send_motion(m_device, static_cast<uint32_t>(time / 1000000), wl_fixed_from_double((x + m_shiftX) * scale), wl_fixed_from_double((y + m_shiftY) * scale));
    }
}

void Drag::leave()
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->dragLeave();
    }
    if (const auto found = m_offers.find(m_under); found != m_offers.end()) {
        found->second->left();
    }
    m_under = 0;
    if (auto *last = std::exchange(m_device, nullptr)) {
        wl_data_device_send_leave(last);
    }
}

void Drag::drop(uint32_t offer)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->dragDrop(offer);
    }
    if (m_device && offer == m_under) {
        if (const auto found = m_offers.find(offer); found != m_offers.end()) {
            found->second->dropped();
        }
        wl_data_device_send_drop(m_device);
    }
}

void Drag::offer_action(uint32_t offer, uint32_t action)
{
    if (auto *xwm = m_client.bridge().xwm(m_client.wayland())) {
        xwm->dragAction(offer, action);
    }
    if (const auto found = m_offers.find(offer); found != m_offers.end()) {
        found->second->action(action);
    }
}

DragSource *Drag::source(uint32_t number) const
{
    const auto found = m_sources.find(number);
    return found == m_sources.end() ? nullptr : found->second;
}

void Drag::source_target(uint32_t number, std::string_view type)
{
    if (auto *origin = source(number)) {
        origin->target(type);
    }
}

void Drag::source_action(uint32_t number, uint32_t action)
{
    if (auto *origin = source(number)) {
        origin->action(action);
    }
}

void Drag::source_position(uint32_t number, float x, float y, uint32_t foreign)
{
    if (auto *origin = source(number)) {
        origin->position(x, y, foreign != 0);
    }
}

void Drag::updateX11(const DragSource &source, uint32_t actions, std::string_view types)
{
    if (m_active && this->source(*m_active) == &source) {
        kdp::drag::update_x11_source(m_client.channel(), m_id, *m_active, actions, types);
    }
}

void Drag::acceptX11(uint32_t offer, std::string_view type, uint32_t actions, uint32_t preferred)
{
    kdp::drag::accept(m_client.channel(), m_id, offer, type);
    kdp::drag::set_actions(m_client.channel(), m_id, offer, actions, preferred, 0);
}

void Drag::receiveX11(uint32_t offer, std::string_view type, kdp::UniqueFd to)
{
    kdp::drag::receive(m_client.channel(), m_id, offer, type, std::move(to));
}

void Drag::finishX11(uint32_t offer, bool success)
{
    if (success) {
        kdp::drag::finish(m_client.channel(), m_id, offer);
    } else {
        discard(offer);
    }
}

void Drag::send(uint32_t number, std::string_view type, kdp::UniqueFd to)
{
    if (auto *origin = source(number)) {
        origin->transfer(type, std::move(to));
    }
}

void Drag::drop_performed(uint32_t number)
{
    if (m_active == number) {
        m_active.reset();
        m_icon = {};
        m_attached = {};
    }
    if (auto *origin = source(number)) {
        origin->performed();
    }
}

void Drag::finished(uint32_t number)
{
    end(number, true);
}

void Drag::cancelled(uint32_t number)
{
    end(number, false);
}

void Drag::end(uint32_t number, bool success)
{
    if (m_active == number) {
        m_active.reset();
        m_icon = {};
        m_attached = {};
    }
    auto found = m_sources.extract(number);
    if (found) {
        found.mapped()->ended(success);
    }
}

void Drag::discard(uint32_t offer)
{
    kdp::drag::discard(m_client.channel(), m_id, offer);
}
}
