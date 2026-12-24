// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include "../bridge.h"
#include "../kind.h"
#include "../patience.h"
#include "../pictures.h"
#include "../programs.h"
#include "../seat.h"
#include "../text.h"
#include "surface.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <iterator>
#include <limits>
#include <set>
#include <unistd.h>

namespace bridge::x11
{
namespace
{
constexpr uint32_t longestIcon = 1 << 21;
constexpr uint32_t focused = 1;
constexpr uint32_t maximised = 2;
constexpr uint32_t maximisedAcross = 524288;
constexpr uint32_t maximisedAlong = 1048576;
constexpr uint32_t partlyMaximised = maximisedAcross | maximisedAlong;
constexpr uint32_t fullscreen = 4;
constexpr uint32_t minimised = 16;
constexpr uint32_t above = 16384;
constexpr uint32_t below = 32768;
constexpr uint32_t demandsAttention = 8192;
constexpr uint32_t bareHint = 16;
constexpr uint32_t menuHint = 32;
constexpr uint32_t tooltipHint = 64;

constexpr uint32_t askedX = 1;
constexpr uint32_t askedY = 2;
constexpr uint32_t askedWidth = 4;
constexpr uint32_t askedHeight = 8;
constexpr uint32_t askedByTool = 16;
constexpr uint32_t topLeft = 3;
constexpr uint32_t widestMargin = 4096;
constexpr int longestRedraw = 200;
constexpr uint16_t geometryParts = XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT;

uint32_t gravityOf(uint32_t gravity, uint32_t other)
{
    constexpr std::array<uint32_t, 11> edges{0, 3, 2, 6, 1, 0, 4, 9, 8, 12, 16};
    return gravity && gravity < edges.size() ? edges[gravity] : other;
}

struct Type {
    Atom atom;
    WindowKind kind;
};
constexpr std::array<Type, 14> types = {{
    {Atom::_NET_WM_WINDOW_TYPE_NORMAL, NormalKind},
    {Atom::_NET_WM_WINDOW_TYPE_DESKTOP, DesktopKind},
    {Atom::_NET_WM_WINDOW_TYPE_DOCK, DockKind},
    {Atom::_NET_WM_WINDOW_TYPE_TOOLBAR, ToolbarKind},
    {Atom::_NET_WM_WINDOW_TYPE_MENU, MenuKind},
    {Atom::_NET_WM_WINDOW_TYPE_DIALOG, DialogKind},
    {Atom::_NET_WM_WINDOW_TYPE_UTILITY, UtilityKind},
    {Atom::_NET_WM_WINDOW_TYPE_SPLASH, SplashKind},
    {Atom::_NET_WM_WINDOW_TYPE_DROPDOWN_MENU, DropdownMenuKind},
    {Atom::_NET_WM_WINDOW_TYPE_POPUP_MENU, PopupMenuKind},
    {Atom::_NET_WM_WINDOW_TYPE_TOOLTIP, TooltipKind},
    {Atom::_NET_WM_WINDOW_TYPE_NOTIFICATION, NotificationKind},
    {Atom::_NET_WM_WINDOW_TYPE_COMBO, ComboBoxKind},
    {Atom::_NET_WM_WINDOW_TYPE_DND, DragIconKind},
}};

std::string_view bytes(const xcb_get_property_reply_t &reply)
{
    return {static_cast<const char *>(xcb_get_property_value(&reply)), static_cast<size_t>(xcb_get_property_value_length(&reply))};
}

std::span<const uint32_t> words(const xcb_get_property_reply_t &reply, xcb_atom_t type)
{
    if (reply.format != 32 || reply.type != type || reply.bytes_after) {
        return {};
    }
    return {static_cast<const uint32_t *>(xcb_get_property_value(&reply)), reply.value_len};
}

std::string latin1(std::string_view text)
{
    std::string converted;
    for (unsigned char ch : text) {
        if (ch >= 128) {
            converted.push_back(static_cast<char>(0xc0 | (ch >> 6)));
            converted.push_back(static_cast<char>(0x80 | (ch & 63)));
        } else {
            converted.push_back(static_cast<char>(ch));
        }
    }
    return cleaned(converted);
}

uint32_t premultiplied(uint32_t point)
{
    const uint32_t alpha = point >> 24;
    const auto light = [&](unsigned shift) {
        return ((point >> shift & 255) * alpha + 127) / 255 << shift;
    };
    return alpha << 24 | light(16) | light(8) | light(0);
}

int16_t coordinate(float dimension)
{
    return static_cast<int16_t>(std::lround(std::clamp(dimension, -32768.f, 32767.f)));
}

uint16_t size(float dimension)
{
    return static_cast<uint16_t>(std::lround(std::clamp(dimension, 1.f, 65535.f)));
}
}

Window::Window(Manager &manager, xcb_window_t xid, bool unmanaged, uint64_t generation)
    : m_manager(manager), m_xid(xid), m_generation(generation), m_unmanaged(unmanaged)
{
}

Window::~Window()
{
    unpair();
    for (wl_event_source *timer : {m_late, m_dropping}) {
        if (timer) {
            wl_event_source_remove(timer);
        }
    }
}

void Window::read()
{
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_connection_t *xcb = m_manager.connection();
    xcb_change_window_attributes(xcb, m_xid, XCB_CW_EVENT_MASK, &events);
    const auto query = xcb_get_geometry(xcb, m_xid);
    m_manager.await(query.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation](const void *data) {
        auto *window = manager->find(xid);
        if (window && window->generation() == generation && data) {
            const auto &geo = *static_cast<const xcb_get_geometry_reply_t *>(data);
            if (!(window->m_geometryChanged & XCB_CONFIG_WINDOW_X)) {
                window->m_x = geo.x;
            }
            if (!(window->m_geometryChanged & XCB_CONFIG_WINDOW_Y)) {
                window->m_y = geo.y;
            }
            if (!(window->m_geometryChanged & XCB_CONFIG_WINDOW_WIDTH)) {
                window->m_width = geo.width;
            }
            if (!(window->m_geometryChanged & XCB_CONFIG_WINDOW_HEIGHT)) {
                window->m_height = geo.height;
            }
        }
    });
    property(m_manager.atom(Atom::_NET_WM_WINDOW_TYPE));
    property(m_manager.atom(Atom::_NET_WM_WINDOW_OPACITY));
    if (!m_unmanaged) {
        applyGeometry(XCB_CONFIG_WINDOW_BORDER_WIDTH);
        for (const auto atom : {XCB_ATOM_WM_NAME, XCB_ATOM_WM_CLASS, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_HINTS}) {
            property(atom);
        }
        for (const auto atom : {Atom::_NET_WM_NAME, Atom::_KDE_NET_WM_DESKTOP_FILE, Atom::_KDE_NET_WM_COLOR_SCHEME, Atom::_GTK_APPLICATION_ID, Atom::WM_PROTOCOLS, Atom::_MOTIF_WM_HINTS,
                                Atom::_NET_WM_STATE, Atom::_NET_WM_ICON, Atom::_NET_WM_PID, Atom::_NET_STARTUP_ID, Atom::_NET_WM_DESKTOP,
                                Atom::_GTK_FRAME_EXTENTS, Atom::_NET_WM_USER_TIME, Atom::_NET_WM_USER_TIME_WINDOW, Atom::WM_WINDOW_ROLE}) {
            property(m_manager.atom(atom));
        }
    }
    const auto barrier = xcb_get_input_focus(xcb);
    m_manager.await(barrier.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation](const void *data) {
        auto *window = manager->find(xid);
        if (window && window->generation() == generation && data) {
            window->m_loaded = true;
            window->open();
        }
    });
}

void Window::property(xcb_atom_t name)
{
    const auto atom = [&](Atom key) { return m_manager.atom(key); };
    const bool opacity = name == atom(Atom::_NET_WM_WINDOW_OPACITY);
    const bool desktop = !m_loaded && name == atom(Atom::_NET_WM_DESKTOP);
    if ((m_unmanaged && !opacity && name != atom(Atom::_NET_WM_WINDOW_TYPE)) || (m_loaded && name == atom(Atom::_NET_WM_STATE))) {
        return;
    }
    const bool icon = name == atom(Atom::_NET_WM_ICON);
    if (!icon && !opacity && !desktop && name != XCB_ATOM_WM_NAME && name != XCB_ATOM_WM_CLASS && name != XCB_ATOM_WM_TRANSIENT_FOR
        && name != XCB_ATOM_WM_NORMAL_HINTS && name != XCB_ATOM_WM_HINTS && name != XCB_ATOM_WM_CLIENT_MACHINE && name != atom(Atom::_NET_WM_NAME) && name != atom(Atom::_NET_WM_PID)
        && name != atom(Atom::_KDE_NET_WM_DESKTOP_FILE) && name != atom(Atom::_KDE_NET_WM_COLOR_SCHEME) && name != atom(Atom::_GTK_APPLICATION_ID) && name != atom(Atom::WM_PROTOCOLS)
        && name != atom(Atom::_NET_STARTUP_ID) && name != atom(Atom::_MOTIF_WM_HINTS) && name != atom(Atom::_NET_WM_WINDOW_TYPE) && name != atom(Atom::_NET_WM_STATE)
        && name != atom(Atom::_GTK_FRAME_EXTENTS) && name != atom(Atom::_NET_WM_USER_TIME) && name != atom(Atom::_NET_WM_USER_TIME_WINDOW) && name != atom(Atom::WM_WINDOW_ROLE)) {
        return;
    }
    if (icon && m_iconPending) {
        m_iconDirty = true;
        return;
    }
    const auto query = xcb_get_property(m_manager.connection(), 0, m_xid, name, XCB_GET_PROPERTY_TYPE_ANY, 0, icon ? longestIcon : desktop ? 1 : 1024);
    const bool timed = name == atom(Atom::_NET_WM_USER_TIME);
    m_iconPending |= icon;
    m_timesAwaited += timed;
    m_manager.await(query.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation, name, icon, timed](const void *data) {
        auto *window = manager->find(xid);
        if (!window || window->generation() != generation) {
            return;
        }
        if (icon) {
            window->m_iconPending = false;
            if (std::exchange(window->m_iconDirty, false)) {
                window->property(name);
                return;
            }
        }
        if (data) {
            window->got(name, static_cast<const xcb_get_property_reply_t *>(data));
        }
        if (timed && !--window->m_timesAwaited && std::exchange(window->m_called, false)) {
            window->activate(0, false);
        }
    });
}

void Window::got(xcb_atom_t name, const xcb_get_property_reply_t *data)
{
    const auto &reply = *data;
    const auto atom = [&](Atom key) { return m_manager.atom(key); };
    const auto string = [&]() {
        if (reply.bytes_after || reply.format != 8 || (reply.type != XCB_ATOM_STRING && reply.type != atom(Atom::UTF8_STRING))) {
            return std::string{};
        }
        auto text = bytes(reply);
        text = text.substr(0, text.find('\0'));
        return reply.type == XCB_ATOM_STRING ? latin1(text) : cleaned(text);
    };
    if (name == atom(Atom::_NET_STARTUP_ID)) {
        m_startup = string();
        activateStartup();
    } else if (name == XCB_ATOM_WM_NAME || name == atom(Atom::_NET_WM_NAME)) {
        (name == XCB_ATOM_WM_NAME ? m_legacyTitle : m_title) = printable(oneLine(string()));
        setTitle();
    } else if (name == atom(Atom::_NET_WM_DESKTOP) && !m_loaded) {
        const auto value = words(reply, XCB_ATOM_CARDINAL);
        if (value.size() == 1) {
            m_requestedDesktop = value.front();
        }
    } else if (name == atom(Atom::_NET_WM_PID)) {
        const auto value = words(reply, XCB_ATOM_CARDINAL);
        m_process = value.empty() ? 0 : value.front();
        setProcess();
    } else if (name == atom(Atom::_NET_WM_WINDOW_OPACITY)) {
        const auto value = words(reply, XCB_ATOM_CARDINAL);
        const float now = value.empty() ? 1 : static_cast<float>(value.front() / static_cast<double>(std::numeric_limits<uint32_t>::max()));
        if (std::exchange(m_opacity, now) != now) {
            setOpacity();
        }
    } else if (name == XCB_ATOM_WM_CLIENT_MACHINE) {
        m_machine = string();
        setProcess();
        setClass();
    } else if (name == atom(Atom::WM_WINDOW_ROLE)) {
        m_role = string();
        setClass();
    } else if (name == XCB_ATOM_WM_CLASS) {
        m_class.clear();
        m_instance.clear();
        if (reply.type == XCB_ATOM_STRING && reply.format == 8 && !reply.bytes_after) {
            auto text = bytes(reply);
            const size_t split = text.find('\0');
            m_instance = latin1(text.substr(0, split));
            if (split != text.npos) {
                text.remove_prefix(split + 1);
                m_class = latin1(text.substr(0, text.find('\0')));
            }
        }
        callOut();
        setClass();
        setApp();
    } else if (name == atom(Atom::_KDE_NET_WM_DESKTOP_FILE) || name == atom(Atom::_GTK_APPLICATION_ID)) {
        (name == atom(Atom::_KDE_NET_WM_DESKTOP_FILE) ? m_app : m_gtkApp) = string();
        if (m_app.ends_with(".desktop")) {
            m_app.resize(m_app.size() - std::string_view(".desktop").size());
        }
        setApp();
    } else if (name == XCB_ATOM_WM_TRANSIENT_FOR) {
        const auto value = words(reply, XCB_ATOM_WINDOW);
        m_parent = value.size() == 1 ? value.front() : static_cast<xcb_window_t>(XCB_WINDOW_NONE);
        setParent();
    } else if (name == XCB_ATOM_WM_NORMAL_HINTS) {
        const auto value = words(reply, XCB_ATOM_WM_SIZE_HINTS);
        m_limits = {};
        if (value.size() >= 9 && (value[0] & 16)) {
            std::copy_n(value.data() + 5, 2, m_limits.data());
        }
        if (value.size() >= 9 && (value[0] & 32)) {
            std::copy_n(value.data() + 7, 2, m_limits.data() + 2);
        }
        for (auto &limit : m_limits) {
            if (limit > 65535) {
                limit = 0;
            }
        }
        m_gravity = value.size() >= 18 && (value[0] & 512) ? gravityOf(value[17], topLeft) : topLeft;
        m_positioned = m_positioned || (!m_loaded && !value.empty() && (value[0] & 5));
        setLimits();
        fitLimits();
    } else if (name == XCB_ATOM_WM_HINTS) {
        const auto value = words(reply, XCB_ATOM_WM_HINTS);
        m_input = value.size() < 2 || !(value[0] & 1) || value[1] != 0;
        if (!m_loaded && value.size() >= 3 && (value[0] & 2) && value[2] == 3) {
            m_wanted |= minimised;
        }
        const uint32_t token = ++m_pixmapToken;
        const xcb_pixmap_t pixmap = value.size() >= 4 && (value[0] & 4) ? static_cast<xcb_pixmap_t>(value[3]) : static_cast<xcb_pixmap_t>(XCB_PIXMAP_NONE);
        const xcb_pixmap_t mask = value.size() >= 8 && (value[0] & 32) ? static_cast<xcb_pixmap_t>(value[7]) : static_cast<xcb_pixmap_t>(XCB_PIXMAP_NONE);
        setPixmap(pixmap, mask, token);
        setHints();
    } else if (name == atom(Atom::WM_PROTOCOLS)) {
        const auto protocols = words(reply, XCB_ATOM_ATOM);
        m_delete = std::ranges::find(protocols, atom(Atom::WM_DELETE_WINDOW)) != protocols.end();
        m_takeFocus = std::ranges::find(protocols, atom(Atom::WM_TAKE_FOCUS)) != protocols.end();
        m_pings = std::ranges::find(protocols, atom(Atom::_NET_WM_PING)) != protocols.end();
        setHints();
    } else if (name == atom(Atom::_MOTIF_WM_HINTS)) {
        const auto value = words(reply, atom(Atom::_MOTIF_WM_HINTS));
        m_decorate = value.size() < 3 || !(value[0] & 2) || value[2] != 0;
        setFraming();
    } else if (name == atom(Atom::_NET_WM_USER_TIME) || name == atom(Atom::_NET_WM_USER_TIME_WINDOW)) {
        m_polite = m_polite || reply.type != XCB_ATOM_NONE;
        if (const auto value = words(reply, XCB_ATOM_CARDINAL); name == atom(Atom::_NET_WM_USER_TIME) && !value.empty()) {
            m_used = value.front();
            sendUserTime();
        }
    } else if (name == atom(Atom::_GTK_FRAME_EXTENTS)) {
        const auto value = words(reply, XCB_ATOM_CARDINAL);
        const Margins before = margins();
        const bool sane = value.size() == 4 && std::ranges::all_of(value, [](uint32_t margin) { return margin <= widestMargin; });
        m_margins = sane ? Margins{value[0], value[2], value[1], value[3]} : Margins{};
        marginsChanged(before);
    } else if (name == atom(Atom::_NET_WM_WINDOW_TYPE)) {
        const auto value = words(reply, XCB_ATOM_ATOM);
        m_type = XCB_ATOM_NONE;
        for (auto kind : value) {
            if (std::ranges::any_of(types, [&](const Type &type) { return kind == atom(type.atom); })) {
                m_type = kind;
                break;
            }
        }
        setFraming();
        setHints();
        setManner();
    } else if (name == atom(Atom::_NET_WM_STATE) && !m_loaded) {
        for (auto value : words(reply, XCB_ATOM_ATOM)) {
            state(1, value, XCB_ATOM_NONE);
        }
    } else if (name == atom(Atom::_KDE_NET_WM_COLOR_SCHEME)) {
        const std::string next = string();
        if (std::exchange(m_colours, next) != next) {
            sendColours();
        }
    } else if (name == atom(Atom::_NET_WM_ICON)) {
        setIcon(reply);
    }
}

void Window::pair(XSurface &surface)
{
    m_surface = &surface;
    m_hung = false;
    surface.paired(this);
    if (m_window) {
        surface.surface().setScreens(m_screens);
        activateStartup();
        surface.surface().applyCached();
        m_manager.client().seat().surfaceBack(m_window);
    } else {
        open();
    }
}

void Window::release()
{
    xcb_connection_t *xcb = m_manager.connection();
    for (const Atom name : {Atom::WM_STATE, Atom::_NET_WM_DESKTOP, Atom::_NET_FRAME_EXTENTS, Atom::_KDE_NET_WM_FRAME_STRUT}) {
        xcb_delete_property(xcb, m_xid, m_manager.atom(name));
    }
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(Atom::_NET_WM_STATE), XCB_ATOM_ATOM, 32, 0, nullptr);
    const auto shift = [&](uint32_t near, uint32_t far, float before, float after) {
        const auto pixels = [&](float border) { return m_contentPlace ? static_cast<int32_t>(std::lround(std::max(border * m_manager.scale(), 0.f))) : 0; };
        return m_gravity & near ? pixels(before) : m_gravity & far ? -pixels(after) : m_gravity ? 0 : (pixels(before) - pixels(after)) / 2;
    };
    const int32_t x = m_x - shift(1, 4, m_borders[0], m_borders[2]);
    const int32_t y = m_y - shift(2, 8, m_borders[1], m_borders[3]);
    xcb_reparent_window(xcb, m_xid, m_manager.root(), coordinate(static_cast<float>(x)), coordinate(static_cast<float>(y)));
}

void Window::undress()
{
    if (m_unmanaged || !m_window || !m_manager.alive()) {
        unpair();
        return;
    }
    XSurface *surface = std::exchange(m_surface, nullptr);
    surface->paired(nullptr);
    if (m_hung) {
        dropRemains();
        m_remains = surface->surface().leave();
    }
}

void Window::dropRemains()
{
    const Surface::Remains old = std::exchange(m_remains, {});
    for (const uint32_t layer : {old.picture, old.node}) {
        if (layer && m_manager.alive()) {
            m_manager.client().display().destroy(layer);
        }
    }
}

void Window::follow()
{
    if (m_unmanaged || m_down == hidden()) {
        return;
    }
    m_down = hidden();
    if (m_down) {
        m_manager.unmap(m_xid);
    } else {
        xcb_map_window(m_manager.connection(), m_xid);
    }
}

void Window::mapAgain()
{
    if (m_unmanaged) {
        return;
    }
    if (!m_down) {
        xcb_map_window(m_manager.connection(), m_xid);
        return;
    }
    setState(minimised, false);
    if (m_desktop && !m_desktop->empty() && *m_desktop != m_manager.currentDesktop()) {
        activate(0, false);
    }
}

void Window::unpair()
{
    if (XSurface *surface = std::exchange(m_surface, nullptr)) {
        surface->paired(nullptr);
    }
    if (m_manager.alive()) {
        for (const uint32_t object : {m_window, m_root}) {
            if (object) {
                m_manager.client().display().destroy(object);
            }
        }
    }
    dropRemains();
    m_patience.reset();
    m_window = 0;
    m_root = 0;
    m_hung = false;
    m_down = false;
    if (const uint32_t global = std::exchange(m_global, 0)) {
        m_manager.client().bridge().callWindow(global, {});
    }
    m_configured = false;
    m_contentPlace.reset();
    m_drawn = {};
    m_serial = 0;
    m_asked = false;
}

void Window::open()
{
    if (!m_surface || m_window || !m_loaded) {
        return;
    }
    Client &client = m_manager.client();
    m_root = client.makeLayer();
    m_window = m_root ? client.display().allocate_id(kdp::ObjectType::window) : 0;
    if (!m_window) {
        client.fail("too many X windows");
        return;
    }
    client.display().listen(m_window, static_cast<kdp::WindowEvents *>(this));
    kdp::connection::create_window(client.channel(), Client::home, m_window, m_root, 1);
    sendUserTime();
    setTitle();
    setClass();
    setApp();
    setProcess();
    if (m_opacity != 1) {
        setOpacity();
    }
    m_manager.refreshParents();
    setLimits();
    setHints();
    setManner();
    setFraming();
    m_sentIcon.reset();
    sendIcon();
    sendColours();
    activateStartup();
    if (m_unmanaged || popupHint()) {
        kdp::window::set_place(client.channel(), m_window, m_x / m_manager.scale(), m_y / m_manager.scale());
    } else {
        askPlace(m_positioned ? askedX | askedY : askedWidth | askedHeight, m_x, m_y, m_width, m_height, m_gravity);
    }
    for (uint32_t state : {maximised, maximisedAcross, maximisedAlong, fullscreen, minimised, above, below}) {
        if (m_wanted & state) {
            kdp::window::set_state(client.channel(), m_window, state, 1);
        }
    }
}

void Window::painted()
{
    Client &client = m_manager.client();
    const Extent dimensions = m_surface->surface().size();
    if (!m_hung && (dimensions.width <= 0 || dimensions.height <= 0)) {
        return;
    }
    const float factor = m_manager.scale();
    if (dimensions.width == m_width && dimensions.height == m_height) {
        m_drawn = margins();
        acknowledge();
    }
    const auto inner = [factor](int32_t length, uint32_t margin) {
        return static_cast<float>(std::max(length - static_cast<int32_t>(margin), std::min(length, 1))) / factor;
    };
    m_surface->surface().setOrigin(m_drawn.left, m_drawn.top);
    if (!std::exchange(m_hung, true)) {
        kdp::transaction::set_parent(client.change(), client.transaction(), m_surface->surface().node(), m_root);
        if (m_remains.node) {
            kdp::transaction::set_parent(client.change(), client.transaction(), m_remains.node, 0);
            if (!m_dropping) {
                m_dropping = wl_event_loop_add_timer(client.bridge().loop(), [](void *data) {
                    static_cast<Window *>(data)->dropRemains();
                    return 0;
                }, this);
            }
            if (m_dropping) {
                wl_event_source_timer_update(m_dropping, longestRedraw);
            }
        }
    }
    kdp::transaction::set_size(client.change(), client.transaction(), m_root, inner(dimensions.width, m_drawn.across()), inner(dimensions.height, m_drawn.along()));
}

void Window::acknowledge()
{
    if (const uint32_t serial = std::exchange(m_serial, 0)) {
        wl_event_source_timer_update(m_late, 0);
        kdp::window::ack_configure(m_manager.client().channel(), m_window, serial);
    }
}

Window::Margins Window::margins() const
{
    return m_framed || m_unmanaged ? Margins{} : m_margins;
}

void Window::marginsChanged(const Margins &before)
{
    const Margins now = margins();
    if (now == before) {
        return;
    }
    setLimits();
    if (m_window) {
        const auto along = [](uint16_t length, uint32_t old, uint32_t margin) {
            return static_cast<uint16_t>(std::clamp<int64_t>(int64_t{length} - old + margin, 1, UINT16_MAX));
        };
        m_x = static_cast<int16_t>(m_x + static_cast<int32_t>(before.left) - static_cast<int32_t>(now.left));
        m_y = static_cast<int16_t>(m_y + static_cast<int32_t>(before.top) - static_cast<int32_t>(now.top));
        m_width = along(m_width, before.across(), now.across());
        m_height = along(m_height, before.along(), now.along());
        applyGeometry(geometryParts);
    }
}

void Window::askPlace(uint32_t parts, int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t gravity)
{
    const Margins around = margins();
    const float factor = m_manager.scale();
    const auto position = [factor](int32_t start, uint32_t margin) {
        return static_cast<float>(std::clamp<int64_t>(int64_t{start} + margin, INT16_MIN, INT16_MAX)) / factor;
    };
    const auto length = [factor](uint32_t whole, uint32_t margin) {
        return static_cast<float>(std::max<int64_t>(int64_t{std::min<uint32_t>(whole, UINT16_MAX)} - margin, 1)) / factor;
    };
    kdp::window::ask_place(m_manager.client().channel(), m_window, position(x, around.left), position(y, around.top),
                           length(width, around.across()), length(height, around.along()), parts, gravity);
}

void Window::fitLimits()
{
    if (!m_window || !m_contentPlace || m_unmanaged) {
        return;
    }
    const auto fit = [](uint16_t length, uint32_t least, uint32_t most) {
        return std::max(most ? std::min<uint32_t>(length, most) : length, least);
    };
    const uint32_t width = fit(m_width, m_limits[0], m_limits[2]);
    const uint32_t height = fit(m_height, m_limits[1], m_limits[3]);
    if (width != m_width || height != m_height) {
        askPlace(askedWidth | askedHeight, m_x, m_y, width, height, m_gravity);
    }
}

void Window::publishBorders()
{
    const auto pixels = [this](float border) {
        return static_cast<uint32_t>(std::lround(std::max(border * m_manager.scale(), 0.f)));
    };
    const std::array<uint32_t, 4> values{pixels(m_borders[0]), pixels(m_borders[2]), pixels(m_borders[1]), pixels(m_borders[3])};
    for (const Atom name : {Atom::_NET_FRAME_EXTENTS, Atom::_KDE_NET_WM_FRAME_STRUT}) {
        xcb_change_property(m_manager.connection(), XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(name), XCB_ATOM_CARDINAL, 32, values.size(), values.data());
    }
}

void Window::borders(float left, float top, float right, float bottom)
{
    m_borders = {left, top, right, bottom};
    if (!m_unmanaged) {
        publishBorders();
    }
}

void Window::rescale()
{
    setLimits();
    property(m_manager.atom(Atom::_NET_WM_ICON));
    if (!m_window) {
        return;
    }
    if (!m_unmanaged) {
        publishBorders();
    }
    if (m_unmanaged) {
        kdp::window::set_place(m_manager.client().channel(), m_window, m_x / m_manager.scale(), m_y / m_manager.scale());
    } else if (m_contentPlace) {
        const auto [x, y] = *m_contentPlace;
        place(x, y);
    }
}

void Window::setTitle()
{
    if (m_window) {
        kdp::window::set_title(m_manager.client().channel(), m_window, title());
    }
}

const std::string &Window::title() const
{
    return m_title.empty() ? m_legacyTitle : m_title;
}

std::string Window::appName() const
{
    const std::string &told = m_app.empty() ? m_gtkApp : m_app;
    return told.empty() ? m_manager.client().bridge().applicationOfClass(m_instance) : told;
}

void Window::setApp()
{
    if (m_window) {
        const std::string name = appName();
        const bool classed = name.empty();
        if (std::exchange(m_classed, classed) != classed) {
            setManner();
        }
        kdp::window::set_app(m_manager.client().channel(), m_window, m_classed ? m_class : name);
    }
}

void Window::setClass()
{
    if (m_window && !m_unmanaged) {
        kdp::window::set_class(m_manager.client().channel(), m_window, m_instance, m_class, m_role, m_machine);
    }
}

void Window::callOut()
{
    if (m_global) {
        m_manager.client().bridge().callWindow(m_global, m_instance);
    }
}

xcb_window_t Window::parent() const
{
    return m_parent == m_xid || m_unmanaged ? static_cast<xcb_window_t>(XCB_WINDOW_NONE) : m_parent;
}

void Window::setParent()
{
    if (m_window) {
        const auto *above = m_manager.find(parent());
        kdp::window::set_parent(m_manager.client().channel(), m_window, above && !above->unmanaged() ? above->window() : 0);
        setManner();
    }
}

uint32_t Window::windowKind() const
{
    const auto known = std::ranges::find_if(types, [&](const Type &type) {
        return m_type == m_manager.atom(type.atom);
    });
    if (m_type && known != types.end()) {
        return known->kind;
    }
    return parent() ? DialogKind : NormalKind;
}

void Window::setManner()
{
    if (m_window) {
        kdp::window::set_manner(m_manager.client().channel(), m_window, windowKind(), exactTrait | (m_modal ? modalTrait : 0u) | (m_unmanaged ? unmanagedTrait : 0u) | (m_classed ? classedTrait : 0u));
        publishActions();
    }
}

void Window::setLimits()
{
    if (m_window) {
        const Margins around = margins();
        const float factor = m_manager.scale();
        const auto inner = [factor](uint32_t limit, uint32_t margin) {
            return limit ? static_cast<float>(limit > margin ? limit - margin : 1) / factor : 0;
        };
        kdp::window::set_limits(m_manager.client().channel(), m_window, inner(m_limits[0], around.across()), inner(m_limits[1], around.along()),
                                inner(m_limits[2], around.across()), inner(m_limits[3], around.along()));
        publishActions();
    }
}

void Window::setHints()
{
    if (!m_window) {
        return;
    }
    const auto atom = [&](Atom key) { return m_manager.atom(key); };
    uint32_t level = 2;
    bool skip = m_skip;
    bool keys = m_input || m_takeFocus;
    const uint32_t popup = popupHint();
    if (m_unmanaged || popup || m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DND)) {
        level = 6;
        skip = true;
        keys = false;
    } else if (m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DESKTOP) || m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DOCK)
               || m_type == atom(Atom::_NET_WM_WINDOW_TYPE_NOTIFICATION)) {
        level = m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DESKTOP) ? 0 : (m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DOCK) ? 3 : 4);
        keys = false;
        skip = true;
    }
    auto &channel = m_manager.client().channel();
    kdp::window::set_level(channel, m_window, level);
    kdp::window::set_keys(channel, m_window, keys ? 2 : 0);
    kdp::window::set_hints(channel, m_window, popup | (level == 2 ? 0 : bareHint) | (skip ? (level == 2 ? 1 : 3) : 0) | (m_skipSwitcher ? 2 : 0));
    publishActions();
}

uint32_t Window::popupHint() const
{
    const auto atom = [&](Atom key) { return m_manager.atom(key); };
    if (m_type == atom(Atom::_NET_WM_WINDOW_TYPE_TOOLTIP)) {
        return tooltipHint;
    }
    return m_type == atom(Atom::_NET_WM_WINDOW_TYPE_DROPDOWN_MENU) || m_type == atom(Atom::_NET_WM_WINDOW_TYPE_POPUP_MENU)
        || (m_unmanaged && m_type == atom(Atom::_NET_WM_WINDOW_TYPE_MENU)) ? menuHint : 0;
}

void Window::setFraming()
{
    if (m_window) {
        constexpr std::array<uint32_t, 5> framedKinds{NormalKind, ToolbarKind, MenuKind, DialogKind, UtilityKind};
        const Margins before = margins();
        m_framed = !m_unmanaged && m_decorate && std::ranges::find(framedKinds, windowKind()) != framedKinds.end();
        kdp::window::set_framed(m_manager.client().channel(), m_window, m_framed);
        marginsChanged(before);
        if (!m_framed && !m_unmanaged) {
            publishBorders();
        }
    }
}

void Window::setIcon(const xcb_get_property_reply_t &reply)
{
    auto data = words(reply, XCB_ATOM_CARDINAL);
    std::vector<PictureSize> sizes;
    std::vector<std::span<const uint32_t>> all;
    while (data.size() >= 2) {
        const PictureSize size{data[0], data[1]};
        const uint64_t count = uint64_t{size.width} * size.height;
        if (!count || count > data.size() - 2) {
            break;
        }
        if (size.width <= largestPicture && size.height <= largestPicture) {
            sizes.push_back(size);
            all.push_back(data.subspan(2, static_cast<size_t>(count)));
        }
        data = data.subspan(static_cast<size_t>(count) + 2);
    }
    m_icon.reset();
    if (!sizes.empty()) {
        std::set<size_t> chosen{largestOf(sizes)};
        for (const int side : iconSides) {
            const auto wanted = static_cast<uint32_t>(static_cast<float>(side) * m_manager.scale());
            chosen.insert(nearestTo(sizes, wanted, wanted));
        }
        Pictures pictures;
        std::vector<uint32_t> points;
        for (const size_t at : chosen) {
            if (points.size() + all[at].size() <= mostPicturePoints) {
                pictures.sizes.push_back(sizes[at]);
                std::ranges::transform(all[at], std::back_inserter(points), premultiplied);
            }
        }
        pictures.memory = sealedMemory(std::as_bytes(std::span(points)));
        if (pictures.memory) {
            m_icon = std::make_shared<Pictures>(std::move(pictures));
        }
    }
    sendIcon();
}

void Window::sendColours()
{
    if (m_window) {
        kdp::window::set_colours(m_manager.client().channel(), m_window, m_colours);
    }
}

void Window::setPixmap(xcb_pixmap_t pixmap, xcb_pixmap_t mask, uint32_t token)
{
    m_pixmapIcon.reset();
    if (pixmap == XCB_PIXMAP_NONE) {
        sendIcon();
        return;
    }
    const auto query = xcb_get_geometry(m_manager.connection(), pixmap);
    m_manager.await(query.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation, pixmap, mask, token](const void *data) {
        auto *window = manager->find(xid);
        if (!window || window->generation() != generation || window->m_pixmapToken != token) {
            return;
        }
        const auto *geo = static_cast<const xcb_get_geometry_reply_t *>(data);
        if (!geo || !geo->width || !geo->height || geo->width > largestPicture || geo->height > largestPicture || (geo->depth != 1 && geo->depth != 24 && geo->depth != 32)) {
            window->sendIcon();
            return;
        }
        window->readPixmap(pixmap, mask, token, geo->width, geo->height);
    });
}

void Window::readPixmap(xcb_pixmap_t pixmap, xcb_pixmap_t mask, uint32_t token, uint32_t width, uint32_t height)
{
    const auto planes = xcb_get_image(m_manager.connection(), XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height), UINT32_MAX);
    m_manager.await(planes.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation, mask, token, width, height](const void *data) {
        auto *window = manager->find(xid);
        if (!window || window->generation() != generation || window->m_pixmapToken != token) {
            return;
        }
        if (!data) {
            window->sendIcon();
            return;
        }
        const auto &reply = *static_cast<const xcb_get_image_reply_t *>(data);
        const int depth = reply.depth;
        if (depth != 1 && depth != 24 && depth != 32) {
            window->sendIcon();
            return;
        }
        const size_t count = size_t{width} * height;
        const size_t needed = depth == 1 ? ((width + 31) / 32) * 4 * height : count * 4;
        if (static_cast<size_t>(xcb_get_image_data_length(&reply)) < needed) {
            window->sendIcon();
            return;
        }
        const auto *content = reinterpret_cast<const uint8_t *>(xcb_get_image_data(&reply));
        auto points = std::make_shared<std::vector<uint32_t>>(count);
        if (depth == 1) {
            const size_t stride = ((width + 31) / 32) * 4;
            for (uint32_t y = 0; y < height; ++y) {
                for (uint32_t x = 0; x < width; ++x) {
                    const bool set = content[y * stride + x / 8] & (1u << (x & 7));
                    (*points)[size_t{y} * width + x] = set ? 0xff000000 : 0xffffffff;
                }
            }
        } else {
            std::memcpy(points->data(), content, needed);
            if (depth == 24) {
                for (auto &point : *points) {
                    point |= 0xff000000;
                }
            }
        }
        if (mask != XCB_PIXMAP_NONE) {
            window->readMask(mask, points, PictureSize{width, height});
            return;
        }
        auto pictures = std::make_shared<Pictures>();
        pictures->sizes.push_back(PictureSize{width, height});
        pictures->memory = sealedMemory(std::as_bytes(std::span(*points)));
        if (pictures->memory) {
            window->m_pixmapIcon = std::move(pictures);
            window->sendIcon();
        }
    });
}

void Window::readMask(xcb_pixmap_t mask, const std::shared_ptr<std::vector<uint32_t>> &points, const PictureSize &size)
{
    const uint32_t token = m_pixmapToken;
    const auto publish = [manager = &m_manager, xid = m_xid, generation = m_generation, token, points, size]() {
        auto *window = manager->find(xid);
        if (!window || window->generation() != generation || window->m_pixmapToken != token) {
            return;
        }
        window->m_pixmapIcon.reset();
        auto pictures = std::make_shared<Pictures>();
        pictures->sizes.push_back(size);
        pictures->memory = sealedMemory(std::as_bytes(std::span(*points)));
        if (pictures->memory) {
            window->m_pixmapIcon = std::move(pictures);
            window->sendIcon();
        }
    };
    const auto query = xcb_get_geometry(m_manager.connection(), mask);
    m_manager.await(query.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation, mask, points, size, publish](const void *data) {
        auto *window = manager->find(xid);
        if (!window || window->generation() != generation || !data) {
            publish();
            return;
        }
        const auto &geo = *static_cast<const xcb_get_geometry_reply_t *>(data);
        if (geo.depth != 1 || geo.width != size.width || geo.height != size.height) {
            publish();
            return;
        }
        const auto bits = xcb_get_image(manager->connection(), XCB_IMAGE_FORMAT_Z_PIXMAP, mask, 0, 0, static_cast<uint16_t>(size.width), static_cast<uint16_t>(size.height), UINT32_MAX);
        manager->await(bits.sequence, [manager, xid, generation, points, size, publish](const void *bitsData) {
            auto *owner = manager->find(xid);
            if (!owner || owner->generation() != generation) {
                return;
            }
            const auto *reply = static_cast<const xcb_get_image_reply_t *>(bitsData);
            const size_t stride = ((size.width + 31) / 32) * 4;
            if (!reply || reply->depth != 1 || static_cast<size_t>(xcb_get_image_data_length(reply)) < stride * size.height) {
                publish();
                return;
            }
            const auto *content = reinterpret_cast<const uint8_t *>(xcb_get_image_data(reply));
            for (uint32_t y = 0; y < size.height; ++y) {
                for (uint32_t x = 0; x < size.width; ++x) {
                    if (!(content[y * stride + x / 8] & (1u << (x & 7)))) {
                        (*points)[size_t{y} * size.width + x] = 0;
                    }
                }
            }
            publish();
        });
    });
}

void Window::sendIcon()
{
    if (!m_window) {
        return;
    }
    auto &channel = m_manager.client().channel();
    const std::shared_ptr<const Pictures> &shown = m_icon ? m_icon : m_pixmapIcon;
    if (shown == m_sentIcon) {
        return;
    }
    if (!shown) {
        kdp::window::set_icon(channel, m_window, "");
    } else if (kdp::UniqueFd memory = shown->copy()) {
        kdp::window::set_icon_pictures(channel, m_window, std::move(memory), shown->shapes());
    } else {
        return;
    }
    m_sentIcon = shown;
}

void Window::setState(uint32_t state, bool on)
{
    if (on == !!(m_wanted & state)) {
        return;
    }
    m_wanted = on ? m_wanted | state : m_wanted & ~state;
    if (m_window) {
        kdp::window::set_state(m_manager.client().channel(), m_window, state, on);
    }
}

void Window::maximise(uint32_t parts)
{
    constexpr uint32_t any = maximised | partlyMaximised;
    const uint32_t state = parts == partlyMaximised ? maximised : parts;
    if ((m_wanted & any) == state) {
        return;
    }
    m_wanted = (m_wanted & ~any) | state;
    if (m_window) {
        kdp::window::set_state(m_manager.client().channel(), m_window, state ? state : maximised, state ? 1 : 0);
    }
}

void Window::state(uint32_t action, xcb_atom_t first, xcb_atom_t second)
{
    if (action > 2) {
        return;
    }
    const auto has = [&](Atom name) {
        return first == m_manager.atom(name) || second == m_manager.atom(name);
    };
    const auto value = [&](bool on) { return action == 2 ? !on : action == 1; };
    uint32_t parts = m_wanted & maximised ? partlyMaximised : m_wanted & partlyMaximised;
    for (const auto &[name, part] : {std::pair{Atom::_NET_WM_STATE_MAXIMIZED_VERT, maximisedAlong}, std::pair{Atom::_NET_WM_STATE_MAXIMIZED_HORZ, maximisedAcross}}) {
        if (has(name)) {
            parts = value(parts & part) ? parts | part : parts & ~part;
        }
    }
    maximise(parts);
    if (has(Atom::_NET_WM_STATE_FULLSCREEN)) {
        setState(fullscreen, value(m_wanted & fullscreen));
    }
    if (has(Atom::_NET_WM_STATE_HIDDEN)) {
        setState(minimised, value(m_wanted & minimised));
    }
    if (has(Atom::_NET_WM_STATE_ABOVE) || has(Atom::_NET_WM_STATE_STAYS_ON_TOP)) {
        setState(above, value(m_wanted & above));
    }
    if (has(Atom::_NET_WM_STATE_BELOW)) {
        setState(below, value(m_wanted & below));
    }
    if (has(Atom::_NET_WM_STATE_MODAL)) {
        m_modal = value(m_modal);
        setManner();
        if (m_window) {
            publishState();
        }
    }
    const std::array<std::pair<Atom, bool *>, 3> skips{{{Atom::_NET_WM_STATE_SKIP_TASKBAR, &m_skip},
                                                       {Atom::_NET_WM_STATE_SKIP_PAGER, &m_skipPager},
                                                       {Atom::_KDE_NET_WM_STATE_SKIP_SWITCHER, &m_skipSwitcher}}};
    for (const auto &[name, skip] : skips) {
        if (has(name)) {
            *skip = value(*skip);
            setHints();
            if (m_window) {
                publishState();
            }
        }
    }
}

void Window::minimize()
{
    m_called = false;
    setState(minimised, true);
}

void Window::publishState()
{
    std::vector<xcb_atom_t> values;
    const auto add = [&](uint32_t state, Atom atom) {
        if (m_states & state) {
            values.push_back(m_manager.atom(atom));
        }
    };
    add(maximised | maximisedAlong, Atom::_NET_WM_STATE_MAXIMIZED_VERT);
    add(maximised | maximisedAcross, Atom::_NET_WM_STATE_MAXIMIZED_HORZ);
    add(fullscreen, Atom::_NET_WM_STATE_FULLSCREEN);
    add(minimised, Atom::_NET_WM_STATE_HIDDEN);
    add(above, Atom::_NET_WM_STATE_ABOVE);
    add(above, Atom::_NET_WM_STATE_STAYS_ON_TOP);
    add(below, Atom::_NET_WM_STATE_BELOW);
    add(focused, Atom::_NET_WM_STATE_FOCUSED);
    add(demandsAttention, Atom::_NET_WM_STATE_DEMANDS_ATTENTION);
    if (m_modal) {
        values.push_back(m_manager.atom(Atom::_NET_WM_STATE_MODAL));
    }
    if (m_skip) {
        values.push_back(m_manager.atom(Atom::_NET_WM_STATE_SKIP_TASKBAR));
    }
    if (m_skipPager) {
        values.push_back(m_manager.atom(Atom::_NET_WM_STATE_SKIP_PAGER));
    }
    if (m_skipSwitcher) {
        values.push_back(m_manager.atom(Atom::_KDE_NET_WM_STATE_SKIP_SWITCHER));
    }
    auto *xcb = m_manager.connection();
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(Atom::_NET_WM_STATE), XCB_ATOM_ATOM, 32, values.size(), values.data());
    const xcb_atom_t state = m_manager.atom(Atom::WM_STATE);
    const uint32_t wmState[] = {hidden() ? 3u : 1u, XCB_WINDOW_NONE};
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_xid, state, state, 32, 2, wmState);
}

void Window::publishActions()
{
    if (!m_window || m_unmanaged) {
        return;
    }
    const uint32_t kind = windowKind();
    const bool full = m_states & fullscreen;
    const bool ordinary = kind == NormalKind || kind == DialogKind;
    const bool tool = kind == ToolbarKind || kind == SplashKind;
    const bool special = tool || kind == DesktopKind || kind == DockKind || kind == NotificationKind || kind == OnScreenDisplayKind
        || kind == CriticalNotificationKind;
    const auto varies = [&](size_t side) { return !m_limits[side + 2] || std::max(m_limits[side], 1u) < m_limits[side + 2]; };
    const bool resizes = !full && !special && (varies(0) || varies(1));
    const auto *owner = m_manager.find(parent());
    const bool ownerGone = parent() && (!owner || owner->hidden());
    const bool minimises = ownerGone || (ordinary && (m_input || m_takeFocus));

    std::vector<xcb_atom_t> actions;
    const auto allow = [&](bool allowed, std::initializer_list<Atom> names) {
        for (const Atom name : names) {
            if (allowed) {
                actions.push_back(m_manager.atom(name));
            }
        }
    };
    allow(!full && (!special || tool), {Atom::_NET_WM_ACTION_MOVE});
    allow(resizes, {Atom::_NET_WM_ACTION_RESIZE});
    allow(minimises, {Atom::_NET_WM_ACTION_MINIMIZE});
    allow(resizes, {Atom::_NET_WM_ACTION_MAXIMIZE_VERT, Atom::_NET_WM_ACTION_MAXIMIZE_HORZ});
    allow(ordinary, {Atom::_NET_WM_ACTION_FULLSCREEN});
    allow(true, {Atom::_NET_WM_ACTION_CHANGE_DESKTOP});
    allow(!special, {Atom::_NET_WM_ACTION_CLOSE});
    if (actions != m_actions) {
        m_actions = std::move(actions);
        xcb_change_property(m_manager.connection(), XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(Atom::_NET_WM_ALLOWED_ACTIONS), XCB_ATOM_ATOM, 32, m_actions.size(), m_actions.data());
    }
}

void Window::sendProtocol(Atom protocol, uint32_t about)
{
    xcb_client_message_event_t message{};
    message.response_type = XCB_CLIENT_MESSAGE;
    message.format = 32;
    message.window = m_xid;
    message.type = m_manager.atom(Atom::WM_PROTOCOLS);
    message.data.data32[0] = m_manager.atom(protocol);
    message.data.data32[1] = m_manager.timestamp();
    message.data.data32[2] = about;
    xcb_send_event(m_manager.connection(), 0, m_xid, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&message));
}

void Window::focus()
{
    if (m_input) {
        xcb_set_input_focus(m_manager.connection(), XCB_INPUT_FOCUS_POINTER_ROOT, m_xid, XCB_CURRENT_TIME);
    }
    if (m_takeFocus) {
        sendProtocol(Atom::WM_TAKE_FOCUS);
    }
}

void Window::activate(uint32_t timestamp, bool tool)
{
    m_called = !tool && !timestamp && m_timesAwaited;
    if (m_called) {
        return;
    }
    if (m_window) {
        kdp::window::request_x11_activation(m_manager.client().channel(), m_window, timestamp, tool);
    }
}

void Window::sendUserTime()
{
    if (m_window && !m_unmanaged) {
        kdp::window::set_user_time(m_manager.client().channel(), m_window, m_used, m_manager.born(m_xid).value_or(UINT32_MAX));
    }
}

uint32_t Window::process() const
{
    std::array<char, HOST_NAME_MAX + 1> here{};
    gethostname(here.data(), HOST_NAME_MAX);
    const bool local = m_machine.empty() || m_machine == "localhost" || m_machine == here.data();
    return local ? m_process : 0;
}

void Window::setProcess()
{
    if (m_window) {
        kdp::window::set_process(m_manager.client().channel(), m_window, process());
    }
}

void Window::setOpacity()
{
    if (m_window) {
        kdp::window::set_opacity(m_manager.client().channel(), m_window, m_opacity);
    }
}

void Window::activateStartup()
{
    if (m_window && m_surface && !m_startup.empty()) {
        kdp::connection::activate_layer(m_manager.client().channel(), Client::home, m_root, std::exchange(m_startup, {}));
    }
}

void Window::close()
{
    if (m_unmanaged || popupHint()) {
        xcb_unmap_window(m_manager.connection(), m_xid);
    } else if (m_delete) {
        sendProtocol(Atom::WM_DELETE_WINDOW);
        ping();
    } else {
        xcb_kill_client(m_manager.connection(), m_xid);
    }
}

void Window::ping()
{
    Bridge &bridge = m_manager.client().bridge();
    if (!m_pings || !m_window || bridge.forbearance.limit.count() <= 0 || (m_patience && m_patience->waits())) {
        return;
    }
    if (!m_patience) {
        m_patience = std::make_unique<Patience>(bridge, [this](bool responding) {
            if (m_window) {
                kdp::window::set_state(m_manager.client().channel(), m_window, notResponding, responding ? 0 : 1);
            }
        }, [this](uint32_t time) {
            Suspect suspect;
            suspect.x11 = true;
            suspect.process = m_process;
            suspect.title = title();
            suspect.app = appName();
            if (suspect.app.empty()) {
                suspect.app = m_class;
            }
            suspect.handle = std::to_string(m_xid);
            suspect.time = time;
            if (!process() && !m_machine.empty()) {
                suspect.machine = m_machine;
            }
            return suspect;
        });
    }
    sendProtocol(Atom::_NET_WM_PING, m_xid);
    m_patience->expectOnly(m_manager.timestamp());
}

void Window::answered(uint32_t time)
{
    if (m_patience) {
        m_patience->heard(time);
    }
}

void Window::kill()
{
    const auto number = static_cast<pid_t>(process());
    if (number > 1 && number != getpid()) {
        ::kill(number, SIGTERM);
    }
    xcb_kill_client(m_manager.connection(), m_xid);
}

void Window::moveResize(uint32_t direction, uint32_t serial)
{
    if (!m_window || !serial) {
        return;
    }
    constexpr std::array<uint32_t, 8> edges{3, 2, 6, 4, 12, 8, 9, 1};
    auto &channel = m_manager.client().channel();
    if (direction < edges.size()) {
        kdp::window::begin_resize(channel, m_window, serial, edges[direction]);
    } else if (direction == 8) {
        kdp::window::begin_move(channel, m_window, serial);
    }
}

void Window::showMenu(int32_t rootX, int32_t rootY)
{
    if (!m_window) {
        return;
    }
    const auto beside = [this](int32_t root, int32_t corner) {
        return std::clamp((static_cast<float>(root) - static_cast<float>(corner)) / m_manager.scale(), -16384.0f, 16384.0f);
    };
    const Margins around = margins();
    kdp::window::show_menu(m_manager.client().channel(), m_window, beside(rootX, m_x + static_cast<int32_t>(around.left)), beside(rootY, m_y + static_cast<int32_t>(around.top)));
}

void Window::applyGeometry(uint16_t mask)
{
    const std::array<uint32_t, 5> fields{static_cast<uint32_t>(m_x), static_cast<uint32_t>(m_y), m_width, m_height, 0};
    std::array<uint32_t, 5> values{};
    size_t length = 0;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (mask & (1u << i)) {
            values[length++] = fields[i];
        }
    }
    if (length) {
        xcb_configure_window(m_manager.connection(), m_xid, mask, values.data());
    }
}

void Window::notifyGeometry()
{
    xcb_configure_notify_event_t notice{};
    notice.response_type = XCB_CONFIGURE_NOTIFY;
    notice.event = m_xid;
    notice.window = m_xid;
    notice.x = m_x;
    notice.y = m_y;
    notice.width = m_width;
    notice.height = m_height;
    notice.override_redirect = m_unmanaged;
    xcb_send_event(m_manager.connection(), 0, m_xid, XCB_EVENT_MASK_STRUCTURE_NOTIFY, reinterpret_cast<const char *>(&notice));
}

void Window::configureRequest(const xcb_configure_request_event_t &request)
{
    const uint16_t parts = request.value_mask & geometryParts;
    if (request.value_mask & XCB_CONFIG_WINDOW_BORDER_WIDTH) {
        applyGeometry(XCB_CONFIG_WINDOW_BORDER_WIDTH);
    }
    if (request.value_mask & XCB_CONFIG_WINDOW_STACK_MODE) {
        restack(request.stack_mode, request.value_mask & XCB_CONFIG_WINDOW_SIBLING ? request.sibling : static_cast<xcb_window_t>(XCB_WINDOW_NONE), false);
    }
    if (!m_unmanaged && m_contentPlace && parts) {
        const auto part = [&](uint16_t bit, uint32_t asked) { return parts & bit ? asked : 0; };
        m_asked = true;
        askPlace(part(XCB_CONFIG_WINDOW_X, askedX) | part(XCB_CONFIG_WINDOW_Y, askedY) | part(XCB_CONFIG_WINDOW_WIDTH, askedWidth) | part(XCB_CONFIG_WINDOW_HEIGHT, askedHeight),
                 request.x, request.y, request.width, request.height, m_gravity);
        return;
    }
    if (m_unmanaged || !(m_states & (maximised | fullscreen))) {
        m_geometryChanged |= parts;
        m_positioned = m_positioned || parts & (XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
        if (parts & XCB_CONFIG_WINDOW_X) {
            m_x = request.x;
        }
        if (parts & XCB_CONFIG_WINDOW_Y) {
            m_y = request.y;
        }
        if (parts & XCB_CONFIG_WINDOW_WIDTH) {
            m_width = std::max<uint16_t>(1, request.width);
        }
        if (parts & XCB_CONFIG_WINDOW_HEIGHT) {
            m_height = std::max<uint16_t>(1, request.height);
        }
        applyGeometry(parts);
        if (m_window && !m_unmanaged && !popupHint() && parts & (XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y)) {
            askPlace(askedX | askedY, m_x, m_y, m_width, m_height, m_gravity);
        }
    }
    notifyGeometry();
}

void Window::restack(uint32_t mode, xcb_window_t sibling, bool tool)
{
    if (!m_window || m_unmanaged || mode > XCB_STACK_MODE_OPPOSITE) {
        return;
    }
    const Window *other = m_manager.find(sibling);
    kdp::window::ask_order(m_manager.client().channel(), m_window, mode, other && !other->unmanaged() ? other->window() : 0, tool ? 2u : m_polite ? 1u : 0u);
}

void Window::moveResizeRequest(uint32_t flags, int32_t x, int32_t y, uint32_t width, uint32_t height)
{
    if (const uint32_t parts = flags >> 8 & 15; parts && m_contentPlace) {
        askPlace(parts | askedByTool, x, y, width, height, gravityOf(flags & 255, m_gravity));
    }
}

void Window::geometry(const xcb_configure_notify_event_t &geometry)
{
    m_geometryChanged = XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT;
    const bool moved = geometry.x != m_x || geometry.y != m_y;
    m_x = geometry.x;
    m_y = geometry.y;
    m_width = geometry.width;
    m_height = geometry.height;
    if (m_unmanaged && moved && m_window) {
        kdp::window::set_place(m_manager.client().channel(), m_window, m_x / m_manager.scale(), m_y / m_manager.scale());
    }
}

void Window::configure(uint32_t serial, float width, float height, uint32_t states, float)
{
    auto &client = m_manager.client();
    uint16_t mask = 0;
    const bool resigned = m_states & focused && !(states & focused);
    m_states = states;
    if (m_configured) {
        m_wanted = states;
    }
    m_configured = true;
    if (!m_unmanaged) {
        const Margins around = margins();
        const auto change = [&](float dp, uint32_t margin, uint16_t &current, uint16_t bit) {
            if (dp > 0) {
                const auto pixels = size(dp * m_manager.scale() + static_cast<float>(margin));
                if (current != pixels) {
                    current = pixels;
                    mask |= bit;
                }
            }
        };
        change(width, around.across(), m_width, XCB_CONFIG_WINDOW_WIDTH);
        change(height, around.along(), m_height, XCB_CONFIG_WINDOW_HEIGHT);
        applyGeometry(mask);
        if (std::exchange(m_asked, false) && !mask) {
            notifyGeometry();
        }
        follow();
        publishState();
        publishActions();
        if (resigned) {
            m_manager.resign(m_xid);
        }
    }
    if (m_contentPlace && (mask || m_serial)) {
        if (!m_late) {
            m_late = wl_event_loop_add_timer(client.bridge().loop(), [](void *data) {
                auto &window = *static_cast<Window *>(data);
                window.acknowledge();
                window.m_manager.client().change();
                window.m_manager.client().commit({}, window.hidden());
                return 0;
            }, this);
        }
        if (m_late) {
            if (!std::exchange(m_serial, serial)) {
                wl_event_source_timer_update(m_late, longestRedraw);
            }
            return;
        }
    }
    kdp::window::ack_configure(client.channel(), m_window, serial);
    if (m_surface) {
        m_surface->surface().applyCached();
    }
    client.change();
    client.commit({}, hidden());
}

void Window::screens(uint32_t home, uint32_t main, std::span<const std::byte> all)
{
    m_screens = Whereabouts::of(home, main, all);
    if (m_surface) {
        m_surface->surface().setScreens(m_screens);
    }
}

void Window::place(float x, float y)
{
    if (m_unmanaged) {
        return;
    }
    m_contentPlace = std::array{x, y};
    const Margins around = margins();
    const int16_t left = coordinate(std::round(x * m_manager.scale()) - static_cast<float>(around.left));
    const int16_t top = coordinate(std::round(y * m_manager.scale()) - static_cast<float>(around.top));
    if (left != m_x || top != m_y) {
        m_x = left;
        m_y = top;
        applyGeometry(XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
    }
    m_asked = false;
    notifyGeometry();
}

void Window::setDesktop(std::string_view id)
{
    m_desktop = id;
    publishDesktop();
}

void Window::publishDesktop()
{
    if (m_desktop && !m_unmanaged) {
        if (const auto number = m_manager.desktopNumber(*m_desktop)) {
            xcb_change_property(m_manager.connection(), XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(Atom::_NET_WM_DESKTOP),
                                XCB_ATOM_CARDINAL, 32, 1, &*number);
        }
    }
}

void Window::number(uint32_t window)
{
    m_global = window;
    callOut();
    if (const auto wanted = std::exchange(m_requestedDesktop, std::nullopt)) {
        m_manager.moveToDesktop(window, *wanted);
    }
    m_manager.restack();
}
}
