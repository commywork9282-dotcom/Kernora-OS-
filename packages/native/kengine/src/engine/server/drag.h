// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "wire.h"

#include <map>
#include <optional>
#include <string>

namespace kengine
{
class Desktop;
class WindowOwner;

class DragEndpoint
{
public:
    virtual ~DragEndpoint() = default;
    virtual void enter(uint32_t offer, uint32_t serial, LayerId layer, Point at, bool sourced, uint32_t actions, std::string_view types) = 0;
    virtual void motion(Nanoseconds time, Point at) = 0;
    virtual void leave() = 0;
    virtual void drop(uint32_t offer) = 0;
    virtual void offerAction(uint32_t offer, uint32_t action) = 0;
    virtual void target(uint32_t source, std::string_view type) = 0;
    virtual void sourceAction(uint32_t source, uint32_t action) = 0;
    virtual void sourcePosition(uint32_t source, Point at, bool foreign) = 0;
    virtual void transfer(uint32_t source, std::string_view type, kdp::UniqueFd to) = 0;
    virtual void performed(uint32_t source) = 0;
    virtual void finished(uint32_t source) = 0;
    virtual void cancelled(uint32_t source) = 0;
};

class Drag
{
public:
    explicit Drag(Desktop &desktop);
    bool active() const;
    std::optional<uint32_t> cursor() const;
    bool x11() const;
    bool isIcon(LayerId layer) const;
    void connect(WindowOwner &owner, DragEndpoint &endpoint);
    void disconnect(WindowOwner &owner);
    bool start(WindowOwner &owner, uint32_t source, uint32_t serial, LayerId origin, LayerId icon, Point offset,
               uint32_t actions, std::string_view types, bool x11);
    void cancelSource(WindowOwner &owner, uint32_t source);
    void updateX11(WindowOwner &owner, uint32_t source, uint32_t actions, std::string_view types);
    void offset(WindowOwner &owner, uint32_t source, Point offset);
    void attach(WindowOwner &owner, uint32_t source, uint32_t window, Point offset);
    void accept(WindowOwner &owner, uint32_t offer, std::string_view type);
    void actions(WindowOwner &owner, uint32_t offer, uint32_t mask, uint32_t preferred, bool legacy);
    void receive(WindowOwner &owner, uint32_t offer, std::string_view type, kdp::UniqueFd to);
    bool finish(WindowOwner &owner, uint32_t offer);
    void discard(WindowOwner &owner, uint32_t offer);
    void layerGone(LayerId layer);
    void windowGone(uint32_t window);
    void refresh(Nanoseconds time);
    void pointer(Nanoseconds time, Point at);
    void button(Nanoseconds time, uint32_t button, bool pressed);
    void touch(Nanoseconds time, int32_t finger, Point at);
    void lift(Nanoseconds time, int32_t finger);
    void touchCancelled();
    void modifiers();
    void cancel();

private:
    struct Source {
        WindowOwner *owner = nullptr;
        uint32_t number = 0;
        uint32_t actions = 0;
        std::string types;
    };
    struct Offer {
        WindowOwner *owner = nullptr;
        uint32_t number = 0;
        LayerId layer = 0;
        uint32_t window = 0;
        Point at;
        std::string accepted;
        uint32_t actions = 0;
        uint32_t preferred = 0;
        uint32_t action = 0;
        bool legacy = false;
        bool negotiated = false;
        bool asked = false;
    };
    struct Grab {
        Source source;
        LayerId origin = 0;
        uint32_t originWindow = 0;
        LayerId icon = 0;
        Point offset;
        Point at;
        uint32_t button = 0;
        std::optional<int32_t> finger;
        uint32_t attached = 0;
        Point attachedOffset;
        std::optional<Point> attachedStart;
        uint32_t target = 0;
        Point settled{-1, -1};
        Nanoseconds raisesAt = 0;
        uint32_t snap = 0;
        uint32_t snapScreen = 0;
        Nanoseconds snapsAt = 0;
        std::optional<Offer> offer;
        LayerId rejected = 0;
        bool x11 = false;
        bool accepted = false;
        uint32_t action = 0;
    };
    struct Dropped {
        Source source;
        Offer offer;
    };
    struct Match {
        const Source *source = nullptr;
        Offer *offer = nullptr;
        bool dropped = false;
    };

    DragEndpoint *endpoint(const WindowOwner *owner) const;
    Match match(const WindowOwner &owner, uint32_t number);
    bool owns(const WindowOwner &owner, uint32_t source) const;
    void choose(const Source &source, Offer &offer, bool dropped);
    void resetOffer();
    void update(Nanoseconds time, Point at, bool moved);
    void end(Nanoseconds time, bool drop);
    void cancelDropped(const auto &matches);
    void placeIcon();
    void showFate(bool accepted, uint32_t action);
    void moveAttached();
    void follow(uint32_t window);
    void raiseTarget();
    uint32_t nextOffer();

    Desktop &m_desktop;
    std::map<const WindowOwner *, DragEndpoint *> m_endpoints;
    std::optional<Grab> m_grab;
    std::map<uint32_t, Dropped> m_dropped;
    LayerId m_iconSpace = 0;
    uint32_t m_lastOffer = 0;
};
}
