// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"

namespace bridge
{
class DragOffer;

class DragSource
{
public:
    virtual ~DragSource() = default;
    virtual void target(std::string_view type) = 0;
    virtual void action(uint32_t action) = 0;
    virtual void position(float, float, bool) {}
    virtual void transfer(std::string_view type, kdp::UniqueFd to) = 0;
    virtual void performed() = 0;
    virtual void ended(bool success) = 0;
};

class Drag final : private kdp::DragEvents
{
public:
    explicit Drag(Client &client);
    ~Drag() override;

    bool start(DragSource *source, uint32_t serial, Surface &origin, Surface *icon, uint32_t actions, const std::vector<std::string> &types, bool x11 = false);
    void forget(DragSource &source);
    void addDevice(wl_resource *device);
    void removeDevice(wl_resource *device);
    void shiftIcon(Surface &surface, int32_t x, int32_t y);
    bool sourcing() const;
    bool attach(DragSource &source, Surface &surface, int32_t x, int32_t y);
    bool attached(const Surface &surface) const;
    void windowUnmapped(const Surface &surface);
    void windowChanged(Surface &surface);
    void updateX11(const DragSource &source, uint32_t actions, std::string_view types);
    void acceptX11(uint32_t offer, std::string_view type, uint32_t actions, uint32_t preferred);
    void receiveX11(uint32_t offer, std::string_view type, kdp::UniqueFd to);
    void finishX11(uint32_t offer, bool success);

private:
    friend class DragOffer;

    void enter(uint32_t offer, uint32_t serial, uint32_t layer, float x, float y, uint32_t sourced,
               uint32_t actions, std::string_view types) override;
    void motion(uint64_t time, float x, float y) override;
    void leave() override;
    void drop(uint32_t offer) override;
    void offer_action(uint32_t offer, uint32_t action) override;
    void source_target(uint32_t source, std::string_view type) override;
    void source_action(uint32_t source, uint32_t action) override;
    void source_position(uint32_t source, float x, float y, uint32_t foreign) override;
    void send(uint32_t source, std::string_view type, kdp::UniqueFd to) override;
    void drop_performed(uint32_t source) override;
    void finished(uint32_t source) override;
    void cancelled(uint32_t source) override;
    void end(uint32_t source, bool success);
    void discard(uint32_t offer);
    DragSource *source(uint32_t number) const;

    Client &m_client;
    uint32_t m_id;
    std::map<uint32_t, DragSource *> m_sources;
    uint32_t m_lastSource = 0;
    std::optional<uint32_t> m_active;
    std::vector<wl_resource *> m_devices;
    wl_resource *m_device = nullptr;
    std::map<uint32_t, DragOffer *> m_offers;
    uint32_t m_under = 0;
    float m_shiftX = 0;
    float m_shiftY = 0;
    Link<Surface> m_icon;
    int32_t m_iconX = 0;
    int32_t m_iconY = 0;
    Link<Surface> m_attached;
    int32_t m_attachedX = 0;
    int32_t m_attachedY = 0;
};
}
