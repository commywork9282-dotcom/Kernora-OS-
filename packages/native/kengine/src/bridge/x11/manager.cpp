// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager.h"

#include "../bridge.h"
#include "../seat.h"
#include "../text.h"
#include "arrow.h"
#include "drag.h"
#include "selection.h"
#include "../surface.h"
#include "server.h"
#include "surface.h"
#include "window.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <xcb/composite.h>
#include <xcb/randr.h>
#include <xcb/xcbext.h>
#include <xcb/xfixes.h>

namespace bridge::x11
{
namespace
{
constexpr size_t mostWindows = 768;
constexpr size_t mostBorn = 16384;
constexpr size_t mostReplies = 16384;
constexpr size_t mostOutputs = 64;
constexpr size_t mostAtOnce = 256;
constexpr uint32_t allDesktops = UINT32_MAX;
constexpr uint32_t maxDesktops = 20;
constexpr uint32_t maxNameSize = 512;
constexpr std::array roles{Atom::WM_S0, Atom::_NET_WM_CM_S0};

template<typename T>
const T &as(const xcb_generic_event_t &event)
{
    return reinterpret_cast<const T &>(event);
}
}

std::unique_ptr<Manager> Manager::create(Server &server, Client &client, kdp::UniqueFd fd)
{
    xcb_connection_t *xcb = xcb_connect_to_fd(fd.release(), nullptr);
    if (xcb_connection_has_error(xcb)) {
        xcb_disconnect(xcb);
        return {};
    }
    const auto screens = xcb_setup_roots_iterator(xcb_get_setup(xcb));
    if (!screens.rem) {
        xcb_disconnect(xcb);
        return {};
    }
    auto manager = std::unique_ptr<Manager>(new Manager(server, client, xcb, screens.data->root));
    if (!manager->start()) {
        return {};
    }
    manager->publishSize(screens.data->width_in_pixels, screens.data->height_in_pixels);
    return manager;
}

Manager::Manager(Server &server, Client &client, xcb_connection_t *xcb, xcb_window_t root)
    : m_server(server), m_client(client), m_xcb(xcb), m_root(root)
{
}

Manager::~Manager()
{
    for (auto *source : {m_source, m_rest}) {
        if (source) {
            wl_event_source_remove(source);
        }
    }
    m_drag.reset();
    m_selections.reset();
    m_windows.clear();
    xcb_disconnect(m_xcb);
}

bool Manager::alive() const
{
    return m_server.client() != nullptr;
}

bool Manager::start()
{
    m_source = wl_event_loop_add_fd(m_client.bridge().loop(), xcb_get_file_descriptor(m_xcb), WL_EVENT_READABLE, ready, this);
    m_rest = wl_event_loop_add_timer(m_client.bridge().loop(), [](void *data) { return ready(0, 0, data); }, this);
    if (!m_source || !m_rest) {
        return false;
    }
    std::array<xcb_intern_atom_cookie_t, atomNames.size()> requests;
    for (size_t i = 0; i < requests.size(); ++i) {
        requests[i] = xcb_intern_atom(m_xcb, 0, atomNames[i].size(), atomNames[i].data());
    }
    for (size_t i = 0; i < requests.size(); ++i) {
        std::unique_ptr<xcb_intern_atom_reply_t, decltype(&free)> reply(xcb_intern_atom_reply(m_xcb, requests[i], nullptr), free);
        if (!reply || !reply->atom) {
            return false;
        }
        m_atoms[i] = reply->atom;
    }

    const uint32_t rootEvents = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE
        | XCB_EVENT_MASK_FOCUS_CHANGE;
    const auto redirect = xcb_change_window_attributes_checked(m_xcb, m_root, XCB_CW_EVENT_MASK, &rootEvents);
    const auto composite = xcb_composite_redirect_subwindows_checked(m_xcb, m_root, XCB_COMPOSITE_REDIRECT_MANUAL);
    for (const auto request : {redirect, composite}) {
        std::unique_ptr<xcb_generic_error_t, decltype(&free)> error(xcb_request_check(m_xcb, request), free);
        if (error) {
            return false;
        }
    }

    m_support = xcb_generate_id(m_xcb);
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(m_xcb, XCB_COPY_FROM_PARENT, m_support, m_root, 0, 0, 1, 1, 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
    m_nobody = xcb_generate_id(m_xcb);
    constexpr uint32_t unmanaged = 1;
    xcb_create_window(m_xcb, XCB_COPY_FROM_PARENT, m_nobody, m_root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, XCB_CW_OVERRIDE_REDIRECT, &unmanaged);
    xcb_map_window(m_xcb, m_nobody);
    focusNobody();
    for (Atom role : roles) {
        xcb_set_selection_owner(m_xcb, m_support, atom(role), XCB_CURRENT_TIME);
    }
    for (xcb_window_t window : {m_root, m_support}) {
        xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, window, atom(Atom::_NET_SUPPORTING_WM_CHECK), XCB_ATOM_WINDOW, 32, 1, &m_support);
    }
    constexpr std::string_view name = "KWin";
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_support, atom(Atom::_NET_WM_NAME), atom(Atom::UTF8_STRING), 8, name.size(), name.data());
    const std::array supported = {
        atom(Atom::_NET_SUPPORTED), atom(Atom::_NET_SUPPORTING_WM_CHECK), atom(Atom::_NET_CLIENT_LIST), atom(Atom::_NET_CLIENT_LIST_STACKING), atom(Atom::_NET_NUMBER_OF_DESKTOPS),
        atom(Atom::_NET_DESKTOP_GEOMETRY), atom(Atom::_NET_CURRENT_DESKTOP), atom(Atom::_NET_DESKTOP_NAMES), atom(Atom::_NET_ACTIVE_WINDOW), atom(Atom::_NET_WORKAREA), atom(Atom::_NET_DESKTOP_LAYOUT),
        atom(Atom::_NET_CLOSE_WINDOW), atom(Atom::_NET_RESTACK_WINDOW), atom(Atom::_NET_SHOWING_DESKTOP), atom(Atom::_NET_WM_MOVERESIZE), atom(Atom::_NET_MOVERESIZE_WINDOW), atom(Atom::_NET_WM_NAME),
        atom(Atom::_NET_WM_DESKTOP), atom(Atom::_NET_WM_WINDOW_TYPE), atom(Atom::_NET_WM_WINDOW_TYPE_NORMAL), atom(Atom::_NET_WM_WINDOW_TYPE_DESKTOP), atom(Atom::_NET_WM_WINDOW_TYPE_DOCK),
        atom(Atom::_NET_WM_WINDOW_TYPE_TOOLBAR), atom(Atom::_NET_WM_WINDOW_TYPE_MENU), atom(Atom::_NET_WM_WINDOW_TYPE_DIALOG), atom(Atom::_NET_WM_WINDOW_TYPE_UTILITY),
        atom(Atom::_NET_WM_WINDOW_TYPE_SPLASH), atom(Atom::_NET_WM_STATE), atom(Atom::_NET_WM_STATE_MODAL), atom(Atom::_NET_WM_STATE_MAXIMIZED_VERT), atom(Atom::_NET_WM_STATE_MAXIMIZED_HORZ),
        atom(Atom::_NET_WM_STATE_SKIP_TASKBAR), atom(Atom::_NET_WM_STATE_SKIP_PAGER), atom(Atom::_KDE_NET_WM_STATE_SKIP_SWITCHER), atom(Atom::_NET_WM_STATE_HIDDEN),
        atom(Atom::_NET_WM_STATE_FULLSCREEN), atom(Atom::_NET_WM_STATE_ABOVE), atom(Atom::_NET_WM_STATE_STAYS_ON_TOP), atom(Atom::_NET_WM_STATE_BELOW),
        atom(Atom::_NET_WM_STATE_DEMANDS_ATTENTION), atom(Atom::_NET_WM_STATE_FOCUSED), atom(Atom::_NET_WM_ICON), atom(Atom::_NET_WM_PID), atom(Atom::_NET_WM_PING), atom(Atom::_NET_WM_USER_TIME),
        atom(Atom::_NET_STARTUP_ID), atom(Atom::_NET_WM_WINDOW_OPACITY), atom(Atom::_NET_WM_ALLOWED_ACTIONS), atom(Atom::_NET_WM_ACTION_MOVE), atom(Atom::_NET_WM_ACTION_RESIZE),
        atom(Atom::_NET_WM_ACTION_MINIMIZE), atom(Atom::_NET_WM_ACTION_MAXIMIZE_VERT), atom(Atom::_NET_WM_ACTION_MAXIMIZE_HORZ), atom(Atom::_NET_WM_ACTION_FULLSCREEN),
        atom(Atom::_NET_WM_ACTION_CHANGE_DESKTOP), atom(Atom::_NET_WM_ACTION_CLOSE), atom(Atom::_NET_FRAME_EXTENTS), atom(Atom::_KDE_NET_WM_FRAME_STRUT), atom(Atom::_NET_WM_FULL_PLACEMENT),
        atom(Atom::_GTK_FRAME_EXTENTS), atom(Atom::_GTK_SHOW_WINDOW_MENU),
    };
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_SUPPORTED), XCB_ATOM_ATOM, 32, supported.size(), supported.data());
    xcb_client_message_event_t notice{};
    notice.response_type = XCB_CLIENT_MESSAGE;
    notice.format = 32;
    notice.window = m_root;
    const auto manager = xcb_intern_atom(m_xcb, 0, 7, "MANAGER");
    std::unique_ptr<xcb_intern_atom_reply_t, decltype(&free)> reply(xcb_intern_atom_reply(m_xcb, manager, nullptr), free);
    if (!reply) {
        return false;
    }
    notice.type = reply->atom;
    notice.data.data32[2] = m_support;
    for (Atom role : roles) {
        notice.data.data32[1] = atom(role);
        xcb_send_event(m_xcb, 0, m_root, XCB_EVENT_MASK_STRUCTURE_NOTIFY, reinterpret_cast<const char *>(&notice));
    }

    const xcb_query_extension_reply_t *fixes = xcb_get_extension_data(m_xcb, &xcb_xfixes_id);
    if (!fixes || !fixes->present) {
        return false;
    }
    m_selectionEvent = fixes->first_event + XCB_XFIXES_SELECTION_NOTIFY;
    const auto query = xcb_xfixes_query_version(m_xcb, 5, 0);
    await(query.sequence, [this](const void *version) {
        if (!version || static_cast<const xcb_xfixes_query_version_reply_t *>(version)->major_version < 2) {
            m_failed = true;
            return;
        }
        m_selections = std::make_unique<Selections>(*this);
        m_drag = std::make_unique<Xdnd>(*this, *m_selections);
    });

    if (const xcb_query_extension_reply_t *screens = xcb_get_extension_data(m_xcb, &xcb_randr_id); screens && screens->present) {
        m_screenEvent = screens->first_event + XCB_RANDR_SCREEN_CHANGE_NOTIFY;
        xcb_randr_select_input(m_xcb, m_root, XCB_RANDR_NOTIFY_MASK_SCREEN_CHANGE);
        choosePrimary();
    }

    const auto formats = xcb_render_query_pict_formats(m_xcb);
    await(formats.sequence, [this](const void *data) {
        const auto *known = static_cast<const xcb_render_query_pict_formats_reply_t *>(data);
        m_alphaFormat = known ? alphaFormat(*known) : 0;
        dressPointer();
    });

    m_desk = m_client.display().allocate_id(kdp::ObjectType::desk);
    m_client.display().listen(m_desk, static_cast<kdp::DeskEvents *>(this));
    kdp::connection::get_desk(m_client.channel(), Client::home, m_desk);
    const auto tree = xcb_query_tree(m_xcb, m_root);
    await(tree.sequence, [this](const void *data) {
        const auto *children = static_cast<const xcb_query_tree_reply_t *>(data);
        if (!children) {
            return;
        }
        const xcb_window_t *ids = xcb_query_tree_children(children);
        for (size_t i = 0; i < std::min<size_t>(children->children_len, mostWindows); ++i) {
            if (ids[i] != m_support) {
                adopt(ids[i]);
            }
        }
    });
    listClients();
    return true;
}

int Manager::ready(int, uint32_t, void *data)
{
    static_cast<Manager *>(data)->dispatch();
    return 0;
}

void Manager::await(unsigned sequence, Reply callback)
{
    if (m_replies.size() >= mostReplies) {
        xcb_discard_reply(m_xcb, sequence);
        callback(nullptr);
        return;
    }
    m_replies.emplace(sequence, std::move(callback));
}

bool Manager::dispatch()
{
    const auto works = [this] { return !m_failed && alive() && !xcb_connection_has_error(m_xcb); };
    size_t handled = 0;
    for (size_t before = 1; works() && before != handled && handled < mostAtOnce;) {
        before = handled;
        while (handled < mostAtOnce) {
            const std::unique_ptr<xcb_generic_event_t, decltype(&free)> incoming(xcb_poll_for_event(m_xcb), free);
            if (!incoming) {
                break;
            }
            event(*incoming);
            ++handled;
        }
        while (handled < mostAtOnce && !m_replies.empty()) {
            void *reply = nullptr;
            xcb_generic_error_t *error = nullptr;
            if (!xcb_poll_for_reply(m_xcb, m_replies.begin()->first, &reply, &error)) {
                break;
            }
            const auto done = m_replies.extract(m_replies.begin());
            done.mapped()(reply);
            free(reply);
            free(error);
            ++handled;
        }
        if (m_selections) {
            m_selections->flush();
        }
        xcb_flush(m_xcb);
    }
    if (handled >= mostAtOnce) {
        wl_event_source_timer_update(m_rest, 1);
    }
    return works();
}

void Manager::event(const xcb_generic_event_t &raw)
{
    const auto type = raw.response_type & 0x7f;
    if ((raw.response_type & 0x80) && type != XCB_CLIENT_MESSAGE && type != XCB_SELECTION_NOTIFY && type != XCB_UNMAP_NOTIFY) {
        return;
    }
    if (type == XCB_CLIENT_MESSAGE && m_drag && m_drag->message(as<xcb_client_message_event_t>(raw))) {
        return;
    }
    if (m_selections && m_selections->event(type, raw, m_selectionEvent)) {
        return;
    }
    if (m_screenEvent && type == m_screenEvent) {
        choosePrimary();
        return;
    }
    switch (type) {
    case XCB_CREATE_NOTIFY:
        if (const auto &notice = as<xcb_create_notify_event_t>(raw); notice.parent == m_root && !notice.override_redirect && m_born.size() < mostBorn) {
            m_born.insert_or_assign(notice.window, timestamp());
        }
        break;
    case XCB_MAP_REQUEST:
        if (const auto &request = as<xcb_map_request_event_t>(raw); request.parent == m_root) {
            if (Window *window = find(request.window)) {
                window->mapAgain();
            } else {
                mapped(request.window, false);
            }
        }
        break;
    case XCB_MAP_NOTIFY: {
        const auto &notice = as<xcb_map_notify_event_t>(raw);
        if (notice.event == m_root && notice.override_redirect) {
            mapped(notice.window, true);
        }
        break;
    }
    case XCB_CONFIGURE_REQUEST:
        if (const auto &request = as<xcb_configure_request_event_t>(raw); request.parent == m_root) {
            configure(request);
        }
        break;
    case XCB_CONFIGURE_NOTIFY: {
        const auto &notice = as<xcb_configure_notify_event_t>(raw);
        if (notice.window == m_root) {
            publishSize(notice.width, notice.height);
        } else if (notice.event == m_root) {
            if (Window *window = find(notice.window); window && window->unmanaged()) {
                window->geometry(notice);
                verifyStack();
            }
        }
        break;
    }
    case XCB_UNMAP_NOTIFY: {
        const auto &notice = as<xcb_unmap_notify_event_t>(raw);
        const bool told = raw.response_type & 0x80;
        const bool own = !told && m_unmaps.contains(raw.full_sequence);
        if (!told) {
            std::erase_if(m_unmaps, [&](uint32_t each) { return static_cast<int32_t>(each - raw.full_sequence) <= 0; });
        }
        if (notice.event == m_root && !own && (!told || find(notice.window))) {
            gone(notice.window, false);
        }
        break;
    }
    case XCB_DESTROY_NOTIFY:
        gone(as<xcb_destroy_notify_event_t>(raw).window, true);
        break;
    case XCB_PROPERTY_NOTIFY: {
        const auto &notice = as<xcb_property_notify_event_t>(raw);
        if (notice.window == m_root && notice.atom == atom(Atom::_NET_DESKTOP_NAMES) && notice.state == XCB_PROPERTY_NEW_VALUE) {
            readDesktopNames();
        } else if (Window *window = find(notice.window)) {
            window->property(notice.atom);
        }
        break;
    }
    case XCB_FOCUS_IN: {
        const auto &notice = as<xcb_focus_in_event_t>(raw);
        if (notice.event == m_root
            && (notice.detail == XCB_NOTIFY_DETAIL_NONE || notice.detail == XCB_NOTIFY_DETAIL_POINTER_ROOT || notice.detail == XCB_NOTIFY_DETAIL_INFERIOR)) {
            focusLost();
        }
        break;
    }
    case XCB_CLIENT_MESSAGE:
        message(as<xcb_client_message_event_t>(raw));
        break;
    default:
        break;
    }
}

void Manager::adopt(xcb_window_t xid)
{
    const auto generation = ++m_generation;
    m_adopting.insert_or_assign(xid, generation);
    const auto query = xcb_get_window_attributes(m_xcb, xid);
    await(query.sequence, [this, xid, generation](const void *data) {
        const auto now = m_adopting.find(xid);
        if (now == m_adopting.end() || now->second != generation) {
            return;
        }
        m_adopting.erase(now);
        const auto *attributes = static_cast<const xcb_get_window_attributes_reply_t *>(data);
        if (attributes && attributes->map_state != XCB_MAP_STATE_UNMAPPED && attributes->_class == XCB_WINDOW_CLASS_INPUT_OUTPUT) {
            mapped(xid, attributes->override_redirect);
        }
    });
}

void Manager::mapped(xcb_window_t xid, bool unmanaged)
{
    if (m_drag && m_drag->ownsWindow(xid)) {
        return;
    }
    if (xid == m_support || xid == m_nobody || !xid || m_windows.size() >= mostWindows || find(xid)) {
        return;
    }
    auto made = std::make_unique<Window>(*this, xid, unmanaged, ++m_generation);
    Window &window = *made;
    m_windows.emplace(xid, std::move(made));
    window.read();
    if (!unmanaged) {
        dressPointer();
        xcb_map_window(m_xcb, xid);
    }
    if (const auto at = m_serials.find(xid); at != m_serials.end()) {
        serial(xid, at->second);
    }
    listClients();
}

void Manager::gone(xcb_window_t xid, bool destroyed)
{
    if (m_drag) {
        if (m_drag->ownsWindow(xid)) {
            return;
        }
        m_drag->gone(xid);
    }
    if (destroyed && m_selections) {
        m_selections->gone(xid);
    }
    m_adopting.erase(xid);
    m_serials.erase(xid);
    if (destroyed) {
        m_born.erase(xid);
    }
    if (auto old = m_windows.extract(xid)) {
        if (!destroyed && !old.mapped()->unmanaged()) {
            old.mapped()->release();
        }
        old.mapped().reset();
        refreshParents();
        listClients();
    }
    resign(xid);
}

void Manager::serial(xcb_window_t xid, uint64_t value)
{
    if (!value || !xid || (m_serials.size() >= mostWindows && !m_serials.contains(xid))) {
        return;
    }
    const Window *window = find(xid);
    if (window && window->surface() && window->unmanaged()) {
        return;
    }
    m_serials.insert_or_assign(xid, value);
    if (window && !window->surface()) {
        for (Surface *surface : m_client.surfaces) {
            if (surface->kind() == RoleKind::Xwayland) {
                auto &role = *static_cast<XSurface *>(surface->role());
                if (role.serial() == value) {
                    associate(role);
                    return;
                }
            }
        }
    }
}

void Manager::surfacesReady()
{
    for (Surface *surface : m_client.surfaces) {
        if (surface->kind() == RoleKind::Xwayland && surface->role()) {
            associate(*static_cast<XSurface *>(surface->role()));
        }
    }
}

void Manager::associate(XSurface &surface)
{
    if (!surface.serial()) {
        return;
    }
    for (const auto &[xid, value] : m_serials) {
        if (value == surface.serial()) {
            if (Window *window = find(xid); window && !window->surface() && !surface.window()) {
                m_serials.erase(xid);
                window->pair(surface);
            }
            return;
        }
    }
}

void Manager::disassociate(XSurface &surface)
{
    std::erase_if(m_serials, [&](const auto &pair) { return pair.second == surface.serial(); });
    for (const auto &[xid, window] : m_windows) {
        if (window->surface() == &surface) {
            window->undress();
            if (const auto next = m_serials.find(xid); next != m_serials.end()) {
                serial(xid, next->second);
            }
            return;
        }
    }
}

void Manager::configure(const xcb_configure_request_event_t &request)
{
    if (Window *window = find(request.window)) {
        window->configureRequest(request);
        return;
    }
    const std::array<uint32_t, 7> fields{static_cast<uint32_t>(request.x), static_cast<uint32_t>(request.y), request.width,
                                         request.height, request.border_width, request.sibling, request.stack_mode};
    std::array<uint32_t, 7> values{};
    size_t length = 0;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (request.value_mask & (1u << i)) {
            values[length++] = fields[i];
        }
    }
    xcb_configure_window(m_xcb, request.window, request.value_mask & 127, values.data());
}

void Manager::message(const xcb_client_message_event_t &request)
{
    if (request.format != 32) {
        return;
    }
    const auto &data = request.data.data32;
    if (request.type == atom(Atom::WL_SURFACE_SERIAL)) {
        serial(request.window, (uint64_t{data[1]} << 32) | data[0]);
        return;
    }
    if (request.type == atom(Atom::WM_PROTOCOLS) && request.window == m_root && data[0] == atom(Atom::_NET_WM_PING)) {
        if (Window *answering = find(data[2])) {
            answering->answered(data[1]);
        }
        return;
    }
    if (request.type == atom(Atom::_NET_CURRENT_DESKTOP) && request.window == m_root && data[0] < m_desktops.size()) {
        kdp::desk::desktop_action(m_client.channel(), m_desk, static_cast<uint32_t>(kdp::DesktopAction::activate), 0, m_desktops[data[0]].id, 0, {});
        return;
    }
    if (request.type == atom(Atom::_NET_NUMBER_OF_DESKTOPS) && request.window == m_root) {
        if (data[0] >= 1 && data[0] <= maxDesktops) {
            kdp::desk::desktop_action(m_client.channel(), m_desk, static_cast<uint32_t>(kdp::DesktopAction::setCount), 0, {}, data[0], {});
        }
        return;
    }
    if (request.type == atom(Atom::_NET_SHOWING_DESKTOP)) {
        kdp::desk::show_desktop(m_client.channel(), m_desk, data[0] != 0);
        return;
    }
    auto *window = find(request.window);
    if (!window || window->unmanaged()) {
        return;
    }
    if (request.type == atom(Atom::_NET_WM_DESKTOP)) {
        moveToDesktop(window->global(), data[0]);
    } else if (request.type == atom(Atom::_NET_ACTIVE_WINDOW)) {
        window->activate(data[1], data[0] != 1);
    } else if (request.type == atom(Atom::_NET_CLOSE_WINDOW)) {
        window->close();
    } else if (request.type == atom(Atom::_NET_WM_STATE)) {
        window->state(data[0], data[1], data[2]);
    } else if (request.type == atom(Atom::WM_CHANGE_STATE) && data[0] == 3) {
        window->minimize();
    } else if (request.type == atom(Atom::_NET_RESTACK_WINDOW)) {
        window->restack(data[2], data[1], data[0] == 2);
    } else if (request.type == atom(Atom::_NET_MOVERESIZE_WINDOW)) {
        window->moveResizeRequest(data[0], static_cast<int32_t>(data[1]), static_cast<int32_t>(data[2]), data[3], data[4]);
    } else if (request.type == atom(Atom::_NET_WM_MOVERESIZE)) {
        window->moveResize(data[2], m_button);
    } else if (request.type == atom(Atom::_GTK_SHOW_WINDOW_MENU)) {
        window->showMenu(static_cast<int32_t>(data[1]), static_cast<int32_t>(data[2]));
    }
}

void Manager::dragEnter(uint32_t offer, Surface &surface, float x, float y, uint32_t actions, std::string_view types)
{
    if (m_drag) {
        for (const auto &[id, window] : m_windows) {
            if (window->surface() && &window->surface()->surface() == &surface) {
                m_drag->enter(offer, *window, x, y, actions, types);
                return;
            }
        }
    }
    m_client.seat().drag().finishX11(offer, false);
}

void Manager::dragMotion(float x, float y)
{
    if (m_drag) {
        m_drag->motion(x, y);
    }
}

void Manager::dragLeave()
{
    if (m_drag) {
        m_drag->leave();
    }
}

void Manager::dragDrop(uint32_t offer)
{
    if (m_drag) {
        m_drag->drop(offer);
    }
}

void Manager::dragAction(uint32_t offer, uint32_t action)
{
    if (m_drag) {
        m_drag->chosen(offer, action);
    }
}

void Manager::dragOwner(xcb_window_t xid, xcb_timestamp_t time)
{
    if (m_drag) {
        m_drag->owner(xid, time);
    }
}

void Manager::dragTypes(xcb_window_t owner, std::span<const xcb_atom_t> types)
{
    if (m_drag) {
        m_drag->types(owner, types);
    }
}

void Manager::button(uint32_t serial, bool pressed)
{
    m_button = pressed ? serial : 0;
}

xcb_timestamp_t Manager::timestamp() const
{
    return static_cast<xcb_timestamp_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::optional<xcb_timestamp_t> Manager::born(xcb_window_t window) const
{
    const auto known = m_born.find(window);
    return known == m_born.end() ? std::nullopt : std::optional(known->second);
}

void Manager::unmap(xcb_window_t window)
{
    if (m_unmaps.size() >= mostWindows) {
        m_unmaps.erase(m_unmaps.begin());
    }
    m_unmaps.insert(xcb_unmap_window(m_xcb, window).sequence);
}

void Manager::keyboard(uint32_t id)
{
    for (const auto &[xid, window] : m_windows) {
        if (id && window->window() == id && !window->unmanaged()) {
            if (std::exchange(m_focused, xid) != xid) {
                window->focus();
                xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_ACTIVE_WINDOW), XCB_ATOM_WINDOW, 32, 1, &m_focused);
            }
            return;
        }
    }
    resign(m_focused);
}

void Manager::resign(xcb_window_t xid)
{
    if (!xid || m_focused != xid) {
        return;
    }
    m_focused = XCB_WINDOW_NONE;
    focusNobody();
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_ACTIVE_WINDOW), XCB_ATOM_WINDOW, 32, 1, &m_focused);
}

void Manager::focusNobody()
{
    xcb_set_input_focus(m_xcb, XCB_INPUT_FOCUS_POINTER_ROOT, m_nobody, XCB_CURRENT_TIME);
}

void Manager::focusLost()
{
    const auto query = xcb_get_input_focus(m_xcb);
    await(query.sequence, [this](const void *data) {
        const auto *now = static_cast<const xcb_get_input_focus_reply_t *>(data);
        if (!now || (now->focus != XCB_WINDOW_NONE && now->focus != XCB_INPUT_FOCUS_POINTER_ROOT && now->focus != m_root)) {
            return;
        }
        focusNobody();
        if (Window *window = find(m_focused)) {
            window->focus();
        }
    });
}

void Manager::refreshParents()
{
    for (const auto &[xid, window] : m_windows) {
        window->setParent();
    }
}

Window *Manager::find(xcb_window_t xid) const
{
    const auto at = m_windows.find(xid);
    return at == m_windows.end() ? nullptr : at->second.get();
}

float Manager::scale() const
{
    return m_server.scale();
}

void Manager::rescale()
{
    for (Surface *surface : m_client.surfaces) {
        surface->rescale();
    }
    for (const auto &[xid, window] : m_windows) {
        window->rescale();
    }
    publishSize(m_size[0], m_size[1]);
    publishRooms();
    dressPointer();
    m_client.commit({}, false);
}

void Manager::dressPointer()
{
    if (!m_alphaFormat) {
        return;
    }
    std::pair now(kengine::chosenCursor(), scale());
    if (m_arrow != now) {
        setArrow(m_xcb, m_root, *m_alphaFormat, now.first, now.second);
        m_arrow = std::move(now);
    }
}

void Manager::outputsChanged()
{
    const auto &outputs = m_client.bridge().screens().outputs();
    std::erase_if(m_rooms, [&](const auto &room) {
        return std::ranges::none_of(outputs, [&](const auto &output) { return output->screen().name == room.first; });
    });
    publishRooms();
    choosePrimary();
}

void Manager::choosePrimary()
{
    if (!m_screenEvent) {
        return;
    }
    const auto resources = xcb_randr_get_screen_resources_current(m_xcb, m_root);
    await(resources.sequence, [this](const void *data) {
        const auto *known = static_cast<const xcb_randr_get_screen_resources_current_reply_t *>(data);
        if (!known) {
            return;
        }
        const xcb_randr_output_t *outputs = xcb_randr_get_screen_resources_current_outputs(known);
        for (size_t i = 0; i < std::min<size_t>(known->num_outputs, mostOutputs); ++i) {
            const auto info = xcb_randr_get_output_info(m_xcb, outputs[i], known->config_timestamp);
            await(info.sequence, [this, output = outputs[i]](const void *about) {
                const auto *told = static_cast<const xcb_randr_get_output_info_reply_t *>(about);
                const Output *main = m_client.bridge().screens().main();
                if (!told || !main) {
                    return;
                }
                const std::string_view name(reinterpret_cast<const char *>(xcb_randr_get_output_info_name(told)), told->name_len);
                if (name == main->title()) {
                    xcb_randr_set_output_primary(m_xcb, m_root, output);
                }
            });
        }
    });
}

void Manager::publishRoot(Atom name, std::span<const uint32_t> values)
{
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(name), XCB_ATOM_CARDINAL, 32, values.size(), values.data());
}

void Manager::publishSize(uint32_t width, uint32_t height)
{
    m_size = {width, height};
    const auto logical = [this](uint32_t length) { return static_cast<uint32_t>(std::lround(length / scale())); };
    publishRoot(Atom::_NET_DESKTOP_GEOMETRY, std::array{logical(width), logical(height)});
}

void Manager::publishRooms()
{
    if (m_rooms.empty() || m_desktops.empty()) {
        return;
    }
    Room all = m_rooms.begin()->second;
    for (const auto &[output, room] : m_rooms) {
        all = {std::min(all.left, room.left), std::min(all.top, room.top), std::max(all.right, room.right), std::max(all.bottom, room.bottom)};
    }
    const auto pixels = [this](float length) {
        return static_cast<uint32_t>(static_cast<int32_t>(std::lround(std::clamp(length * scale(), -32768.f, 65535.f))));
    };
    std::vector<uint32_t> values;
    for (size_t i = 0; i < m_desktops.size(); ++i) {
        for (const float length : {all.left, all.top, all.right - all.left, all.bottom - all.top}) {
            values.push_back(pixels(length));
        }
    }
    publishRoot(Atom::_NET_WORKAREA, values);
    publishRoot(Atom::_NET_DESKTOP_VIEWPORT, std::vector<uint32_t>(m_desktops.size() * 2));
}

void Manager::room(uint32_t output, float x, float y, float width, float height)
{
    if (width > 0 && height > 0) {
        m_rooms.insert_or_assign(output, Room{x, y, x + width, y + height});
    } else {
        m_rooms.erase(output);
    }
    publishRooms();
    xcb_flush(m_xcb);
}

void Manager::desktop_shown(uint32_t on)
{
    publishRoot(Atom::_NET_SHOWING_DESKTOP, std::array{uint32_t{on != 0}});
    xcb_flush(m_xcb);
}

std::optional<uint32_t> Manager::desktopNumber(std::string_view id) const
{
    if (id.empty()) {
        return allDesktops;
    }
    const auto at = std::ranges::find(m_desktops, id, &Desktop::id);
    if (at == m_desktops.end()) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(at - m_desktops.begin());
}

void Manager::moveToDesktop(uint32_t window, uint32_t number)
{
    if (window && (number == allDesktops || number < m_desktops.size())) {
        const auto id = number == allDesktops ? std::string_view() : std::string_view(m_desktops[number].id);
        kdp::desk::desktop_action(m_client.channel(), m_desk, static_cast<uint32_t>(kdp::DesktopAction::replace), window, id, 0, {});
    }
}

void Manager::desktop_info(std::string_view id, std::string_view name)
{
    m_stagedDesktops.push_back({std::string(id), std::string(name)});
}

void Manager::readDesktopNames()
{
    if (m_readingDesktopNames) {
        m_desktopNamesDirty = true;
        return;
    }
    if (m_desktops.empty() || m_replies.size() >= mostReplies) {
        return;
    }
    m_readingDesktopNames = true;
    const auto utf8 = atom(Atom::UTF8_STRING);
    const auto request = xcb_get_property(m_xcb, 0, m_root, atom(Atom::_NET_DESKTOP_NAMES), utf8, 0, (maxDesktops * (maxNameSize + 1) + 3) / 4);
    await(request.sequence, [this, utf8](const void *data) {
        m_readingDesktopNames = false;
        if (std::exchange(m_desktopNamesDirty, false)) {
            readDesktopNames();
            return;
        }
        const auto *reply = static_cast<const xcb_get_property_reply_t *>(data);
        if (!reply || reply->format != 8 || reply->type != utf8 || reply->bytes_after) {
            return;
        }
        std::string_view names(static_cast<const char *>(xcb_get_property_value(reply)), reply->value_len);
        for (const auto &desktop : m_desktops) {
            if (names.empty()) {
                break;
            }
            const auto end = names.find('\0');
            const auto name = names.substr(0, end);
            if (name.size() <= maxNameSize && name != desktop.name && readable(name)) {
                kdp::desk::desktop_action(m_client.channel(), m_desk, static_cast<uint32_t>(kdp::DesktopAction::rename), 0, desktop.id, 0, name);
            }
            names.remove_prefix(end == names.npos ? names.size() : end + 1);
        }
    });
}

void Manager::desktops_done(uint32_t rows, std::string_view current)
{
    m_desktops = std::exchange(m_stagedDesktops, {});
    const auto count = static_cast<uint32_t>(m_desktops.size());
    const uint32_t lines = std::clamp(rows, 1u, std::max(count, 1u));
    std::string names;
    for (const auto &desktop : m_desktops) {
        names += desktop.name;
        names += '\0';
    }
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_NUMBER_OF_DESKTOPS), XCB_ATOM_CARDINAL, 32, 1, &count);
    publishRoot(Atom::_NET_DESKTOP_LAYOUT, std::array{0u, (count + lines - 1) / lines, lines, 0u});
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_DESKTOP_NAMES), atom(Atom::UTF8_STRING), 8, names.size(), names.data());
    for (const auto &[id, window] : m_windows) {
        window->publishDesktop();
    }
    publishRooms();
    current_desktop(current);
}

void Manager::current_desktop(std::string_view id)
{
    m_currentDesktop = id;
    if (const auto number = desktopNumber(id); number && *number != allDesktops) {
        xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_CURRENT_DESKTOP), XCB_ATOM_CARDINAL, 32, 1, &*number);
    }
    xcb_flush(m_xcb);
}

void Manager::window_desktops(uint32_t window, std::string_view desktops)
{
    const auto at = std::ranges::find_if(m_windows, [&](const auto &entry) { return entry.second->global() == window; });
    if (at != m_windows.end() && !at->second->unmanaged()) {
        at->second->setDesktop(desktops.substr(0, desktops.find('\n')));
        xcb_flush(m_xcb);
    }
}

void Manager::stack(std::span<const std::byte> windows)
{
    m_stack.resize(windows.size() / sizeof(uint32_t));
    if (!m_stack.empty()) {
        std::memcpy(m_stack.data(), windows.data(), m_stack.size() * sizeof(uint32_t));
    }
    restack();
}

void Manager::listClients()
{
    std::vector<const Window *> order;
    for (const auto &[xid, window] : m_windows) {
        if (!window->unmanaged()) {
            order.push_back(window.get());
        }
    }
    std::ranges::sort(order, {}, &Window::generation);
    std::vector<xcb_window_t> ids;
    for (const Window *window : order) {
        ids.push_back(window->xid());
    }
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_CLIENT_LIST), XCB_ATOM_WINDOW, 32, ids.size(), ids.data());
    restack();
}

void Manager::verifyStack()
{
    if (m_checkingStack || m_replies.size() >= mostReplies) {
        return;
    }
    m_checkingStack = true;
    const auto request = xcb_query_tree(m_xcb, m_root);
    await(request.sequence, [this, expected = m_xStack](const void *data) {
        m_checkingStack = false;
        if (!data || expected != m_xStack) {
            return;
        }
        const auto *tree = static_cast<const xcb_query_tree_reply_t *>(data);
        const auto *children = xcb_query_tree_children(tree);
        auto next = expected.begin();
        for (size_t i = 0; i < tree->children_len; ++i) {
            if (find(children[i])) {
                if (next == expected.end() || *next++ != children[i]) {
                    restack(true);
                    return;
                }
            }
        }
    });
}

void Manager::restack(bool force)
{
    std::map<uint32_t, const Window *> globals;
    std::vector<const Window *> remaining;
    for (const auto &[xid, window] : m_windows) {
        if (window->global()) {
            globals.emplace(window->global(), window.get());
        }
        remaining.push_back(window.get());
    }
    std::ranges::sort(remaining, {}, &Window::generation);
    std::vector<xcb_window_t> order;
    std::set<xcb_window_t> added;
    const auto append = [&](bool unmanaged) {
        for (const Window *window : remaining) {
            if (window->unmanaged() == unmanaged && added.insert(window->xid()).second) {
                order.push_back(window->xid());
            }
        }
    };
    for (uint32_t id : m_stack) {
        const auto at = globals.find(id);
        if (at != globals.end() && !at->second->unmanaged()) {
            order.push_back(at->second->xid());
            added.insert(at->second->xid());
        }
    }
    append(false);
    xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, m_root, atom(Atom::_NET_CLIENT_LIST_STACKING), XCB_ATOM_WINDOW, 32, order.size(), order.data());
    for (uint32_t id : m_stack) {
        const auto at = globals.find(id);
        if (at != globals.end() && at->second->unmanaged()) {
            order.push_back(at->second->xid());
            added.insert(at->second->xid());
        }
    }
    append(true);
    if (!force && m_xStack == order) {
        return;
    }
    m_xStack = order;
    xcb_window_t previous = XCB_WINDOW_NONE;
    for (xcb_window_t xid : order) {
        const uint32_t values[] = {previous, XCB_STACK_MODE_ABOVE};
        if (previous) {
            xcb_configure_window(m_xcb, xid, XCB_CONFIG_WINDOW_SIBLING | XCB_CONFIG_WINDOW_STACK_MODE, values);
        } else {
            const uint32_t below = XCB_STACK_MODE_BELOW;
            xcb_configure_window(m_xcb, xid, XCB_CONFIG_WINDOW_STACK_MODE, &below);
        }
        previous = xid;
    }
}

void Manager::selection(uint32_t kind, uint32_t number, std::string_view types)
{
    if (m_selections) {
        m_selections->native(kind, number, types);
    }
}
}
