// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "manager.h"

namespace bridge::x11
{
class Selections
{
public:
    explicit Selections(Manager &manager);
    ~Selections();
    bool event(uint8_t type, const xcb_generic_event_t &event, uint8_t selectionEvent);
    void native(uint32_t kind, uint32_t number, std::string_view types);
    void gone(xcb_window_t xid);
    void flush();
    void dragTargets();
    void dragRead(xcb_atom_t target, kdp::UniqueFd to, xcb_timestamp_t time);
    void dragClaim(uint32_t offer, const std::map<xcb_atom_t, std::string> &types);
    void dragClear(uint32_t offer);

private:
    struct Offer final : kdp::SourceEvents {
        Offer(Selections &selections, uint32_t kind, xcb_atom_t atom);
        void send(std::string_view type, kdp::UniqueFd to) override;
        void cancelled() override;

        Selections &selections;
        uint32_t kind;
        xcb_atom_t atom;
        xcb_window_t owner = XCB_WINDOW_NONE;
        xcb_timestamp_t time = XCB_CURRENT_TIME;
        uint64_t generation = 0;
        xcb_atom_t target = XCB_ATOM_NONE;
        uint32_t source = 0;
        uint32_t number = 0;
        std::pair<uint32_t, std::string> latest;
        unsigned settling = 0;
        std::string mime;
        bool latin = false;
        bool owns = false;
    };

    using Time = std::chrono::steady_clock::time_point;

    struct Read {
        uint32_t kind;
        xcb_window_t owner;
        uint64_t generation;
        xcb_atom_t target;
        kdp::UniqueFd to;
        Time timeout;
        std::vector<char> bytes;
        size_t offset = 0;
        bool targets = false;
        bool incr = false;
        bool fetching = false;
        bool waiting = true;
        bool last = false;
    };

    struct Write {
        xcb_selection_request_event_t request;
        xcb_atom_t property;
        xcb_atom_t target;
        kdp::UniqueFd from;
        Time timeout;
        std::vector<char> bytes;
        bool incr = false;
        bool waiting = false;
        bool eof = false;
        bool latin = false;
        uint32_t codepoint = 0;
        unsigned continuation = 0;
    };

    static int tick(void *data);
    void schedule();
    void owner(xcb_atom_t atom, xcb_window_t owner, xcb_timestamp_t time);
    void read(Offer &offer, xcb_atom_t target, kdp::UniqueFd to, bool targets, xcb_timestamp_t time);
    void fetch(xcb_window_t window, bool initial);
    void fetched(xcb_window_t window, bool initial, const xcb_get_property_reply_t *reply);
    void targets(Offer &offer, std::span<const uint32_t> available);
    void cancel(Offer &offer);
    void take(Offer &offer);
    void release(Offer &offer);
    void drop(xcb_window_t window);
    void request(const xcb_selection_request_event_t &request);
    void requestDrag(const xcb_selection_request_event_t &request, xcb_atom_t property);
    void startWrite(const xcb_selection_request_event_t &request, xcb_atom_t property, xcb_atom_t target,
                    const Offer &offer, std::string_view mime, bool latin);
    void notify(const xcb_selection_request_event_t &request, xcb_atom_t property);
    void property(const xcb_property_notify_event_t &event);
    bool deliver(Write &write);
    bool extract(Write &write);

    Manager &m_manager;
    std::array<Offer, 3> m_offers;
    std::map<xcb_atom_t, std::string> m_dragTypes;
    std::map<xcb_window_t, Read> m_reads;
    std::map<std::pair<xcb_window_t, xcb_atom_t>, Write> m_writes;
    wl_event_source *m_timer;
    std::shared_ptr<Selections *> m_self = std::make_shared<Selections *>(this);
};
}
