// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../drag.h"
#include "manager.h"

namespace bridge::x11
{
class Xdnd final : private DragSource
{
public:
    Xdnd(Manager &manager, Selections &selections);
    ~Xdnd() override;
    void owner(xcb_window_t xid, xcb_timestamp_t time);
    void types(xcb_window_t owner, std::span<const xcb_atom_t> atoms);
    void enter(uint32_t offer, Window &window, float x, float y, uint32_t actions, std::string_view types);
    void motion(float x, float y);
    void leave();
    void drop(uint32_t offer);
    void chosen(uint32_t offer, uint32_t action);
    bool message(const xcb_client_message_event_t &event);
    void gone(xcb_window_t window);
    bool ownsWindow(xcb_window_t window) const;

private:
    struct Outgoing {
        uint32_t offer = 0;
        xcb_window_t target = XCB_WINDOW_NONE;
        xcb_window_t receiver = XCB_WINDOW_NONE;
        float x = 0;
        float y = 0;
        uint32_t allowed = 0;
        uint32_t action = 0;
        uint32_t version = 0;
        std::map<xcb_atom_t, std::string> types;
        bool entered = false;
        bool typesReady = false;
        bool targetReady = false;
        bool dropped = false;
    };

    struct Incoming {
        xcb_window_t owner = XCB_WINDOW_NONE;
        xcb_window_t origin = XCB_WINDOW_NONE;
        xcb_window_t sender = XCB_WINDOW_NONE;
        uint32_t serial = 0;
        xcb_timestamp_t dropTime = XCB_CURRENT_TIME;
        uint32_t action = 0;
        uint32_t allowed = 1;
        std::map<std::string, xcb_atom_t, std::less<>> types;
        bool started = false;
        bool accepted = false;
        bool dropped = false;
        std::optional<bool> result;
    };

    void loaded(xcb_window_t owner);
    void activateOffer(uint32_t offer);
    void checkAware(uint32_t offer, xcb_window_t receiver);
    void sendPosition();
    void clearOffer(bool success);
    void status();
    void finishIncoming();
    void proxy(bool shown);
    void send(xcb_window_t destination, Atom type, const std::array<uint32_t, 5> &words, xcb_window_t logical = XCB_WINDOW_NONE);
    uint32_t actionOf(xcb_atom_t atom) const;
    xcb_atom_t atomOf(uint32_t action) const;
    static int timedOut(void *data);
    static int sourceTimedOut(void *data);
    Drag &seat();

    void target(std::string_view type) override;
    void action(uint32_t action) override;
    void position(float x, float y, bool foreign) override;
    void transfer(std::string_view type, kdp::UniqueFd to) override;
    void performed() override;
    void ended(bool success) override;

    Manager &m_manager;
    Selections &m_selections;
    xcb_window_t m_proxy;
    bool m_proxyShown = false;
    wl_event_source *m_timer;
    wl_event_source *m_sourceTimer;
    Incoming m_fromX;
    std::optional<Outgoing> m_toX;
};
}
