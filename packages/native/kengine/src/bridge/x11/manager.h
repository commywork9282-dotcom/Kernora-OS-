// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../connection.h"
#include "atoms.h"
#include "xcursor.h"

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <xcb/xcb.h>

namespace bridge::x11
{
class Server;
class XSurface;
class Selections;
class Window;
class Xdnd;

class Manager final : private kdp::DeskEvents
{
public:
    static std::unique_ptr<Manager> create(Server &server, Client &client, kdp::UniqueFd fd);
    ~Manager() override;
    bool dispatch();
    void surfacesReady();
    void associate(XSurface &surface);
    void disassociate(XSurface &surface);
    void button(uint32_t serial, bool pressed);
    void keyboard(uint32_t window);
    void resign(xcb_window_t xid);
    void dragEnter(uint32_t offer, Surface &surface, float x, float y, uint32_t actions, std::string_view types);
    void dragMotion(float x, float y);
    void dragLeave();
    void dragDrop(uint32_t offer);
    void dragAction(uint32_t offer, uint32_t action);
    void dragOwner(xcb_window_t xid, xcb_timestamp_t time);
    void dragTypes(xcb_window_t owner, std::span<const xcb_atom_t> atoms);
    uint32_t buttonSerial() const { return m_button; }
    xcb_window_t focusedX() const { return m_focused; }
    void selection(uint32_t kind, uint32_t number, std::string_view types);

    using Reply = std::function<void(const void *)>;
    void await(unsigned sequence, Reply callback);
    xcb_connection_t *connection() const { return m_xcb; }
    xcb_atom_t atom(Atom name) const { return m_atoms[static_cast<size_t>(name)]; }
    Client &client() const { return m_client; }
    xcb_window_t support() const { return m_support; }
    xcb_window_t root() const { return m_root; }
    float scale() const;
    void rescale();
    void outputsChanged();
    void choosePrimary();
    bool alive() const;
    Window *find(xcb_window_t xid) const;
    xcb_timestamp_t timestamp() const;
    std::optional<xcb_timestamp_t> born(xcb_window_t window) const;
    void unmap(xcb_window_t window);
    const std::string &currentDesktop() const { return m_currentDesktop; }
    void restack(bool force = false);
    void refreshParents();
    void moveToDesktop(uint32_t window, uint32_t number);
    std::optional<uint32_t> desktopNumber(std::string_view id) const;

private:
    Manager(Server &server, Client &client, xcb_connection_t *xcb, xcb_window_t root);
    static int ready(int fd, uint32_t mask, void *data);
    bool start();
    void event(const xcb_generic_event_t &event);
    void mapped(xcb_window_t xid, bool unmanaged);
    void adopt(xcb_window_t xid);
    void gone(xcb_window_t xid, bool destroyed);
    void serial(xcb_window_t xid, uint64_t value);
    void configure(const xcb_configure_request_event_t &request);
    void message(const xcb_client_message_event_t &request);
    void readDesktopNames();
    void listClients();
    void publishRoot(Atom name, std::span<const uint32_t> values);
    void publishSize(uint32_t width, uint32_t height);
    void publishRooms();
    void dressPointer();
    void focusNobody();
    void focusLost();
    void verifyStack();

    void opened(uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void title(uint32_t, std::string_view) override {}
    void app(uint32_t, std::string_view) override {}
    void parent(uint32_t, uint32_t) override {}
    void states(uint32_t, uint32_t) override {}
    void place(uint32_t, float, float, float, float) override {}
    void closed(uint32_t) override {}
    void stack(std::span<const std::byte> windows) override;
    void shortcut(uint32_t, uint32_t) override {}
    void pressed(uint32_t) override {}
    void turned(float, int32_t) override {}
    void picked(uint32_t, float, float) override {}
    void menu_wanted(uint32_t, float, float) override {}
    void pointed(float, float) override {}
    void desktop_info(std::string_view id, std::string_view name) override;
    void desktops_done(uint32_t rows, std::string_view current) override;
    void current_desktop(std::string_view id) override;
    void window_desktops(uint32_t window, std::string_view desktops) override;
    void desktop_action(uint32_t, uint32_t, std::string_view, uint32_t, std::string_view) override {}
    void opacity(uint32_t, float) override {}
    void blurring(uint32_t) override {}
    void desktop_shown(uint32_t on) override;
    void launching(std::string_view) override {}
    void room(uint32_t output, float x, float y, float width, float height) override;
    void outline(uint32_t, float, float, float, float) override {}
    void icon(uint32_t, std::string_view) override {}
    void icon_pictures(uint32_t, kdp::UniqueFd, std::span<const std::byte>) override {}
    void task_icon(uint32_t, std::string_view) override {}
    void task_title(uint32_t, std::string_view) override {}
    void task_pictures(uint32_t, kdp::UniqueFd, std::span<const std::byte>) override {}
    void colours(uint32_t, std::string_view) override {}
    void screen_edge(uint32_t, uint32_t) override {}
    void tile(uint32_t, uint32_t) override {}
    void tile_pulled(uint32_t, uint32_t, float, float) override {}
    void active_screen(uint32_t) override {}
    void class_of(uint32_t, std::string_view, std::string_view, std::string_view, std::string_view) override {}
    void rule_changed(std::string_view, std::string_view, std::string_view) override {}
    void window_keys(uint32_t, std::string_view, uint32_t) override {}
    void pointer_at(float, float) override {}
    void rung(uint32_t) override {}

    Server &m_server;
    Client &m_client;
    xcb_connection_t *m_xcb;
    xcb_window_t m_root;
    xcb_window_t m_support = XCB_WINDOW_NONE;
    xcb_window_t m_nobody = XCB_WINDOW_NONE;
    Atoms m_atoms{};
    uint8_t m_selectionEvent = 0;
    uint8_t m_screenEvent = 0;
    bool m_failed = false;
    wl_event_source *m_source = nullptr;
    wl_event_source *m_rest = nullptr;
    uint32_t m_desk = 0;
    uint32_t m_button = 0;
    uint64_t m_generation = 0;
    xcb_window_t m_focused = XCB_WINDOW_NONE;
    std::array<uint32_t, 2> m_size{};
    std::optional<uint32_t> m_alphaFormat;
    std::optional<std::pair<kengine::CursorChoice, float>> m_arrow;
    std::map<xcb_window_t, std::unique_ptr<Window>> m_windows;
    std::map<xcb_window_t, uint64_t> m_serials;
    std::unordered_map<xcb_window_t, xcb_timestamp_t> m_born;
    std::set<uint32_t> m_unmaps;
    std::string m_currentDesktop;
    std::map<xcb_window_t, uint64_t> m_adopting;
    std::vector<xcb_window_t> m_xStack;
    bool m_checkingStack = false;
    std::vector<uint32_t> m_stack;
    std::map<unsigned, Reply> m_replies;
    std::unique_ptr<Selections> m_selections;
    std::unique_ptr<Xdnd> m_drag;
    struct Desktop {
        std::string id;
        std::string name;
    };
    std::vector<Desktop> m_desktops;
    std::vector<Desktop> m_stagedDesktops;
    struct Room {
        float left = 0;
        float top = 0;
        float right = 0;
        float bottom = 0;
    };
    std::map<uint32_t, Room> m_rooms;
    bool m_readingDesktopNames = false;
    bool m_desktopNamesDirty = false;
};
}
