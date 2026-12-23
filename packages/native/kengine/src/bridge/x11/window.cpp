// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include "../icon.h"
#include "../kind.h"
#include "../text.h"
#include "surface.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <unistd.h>

namespace bridge::x11
{
namespace
{
constexpr uint32_t focused = 1;
constexpr uint32_t maximised = 2;
constexpr uint32_t fullscreen = 4;
constexpr uint32_t minimised = 16;
constexpr uint32_t above = 16384;
constexpr uint32_t below = 32768;
constexpr uint32_t demandsAttention = 8192;
constexpr uint32_t bareHint = 16;
constexpr uint32_t menuHint = 32;
constexpr uint32_t tooltipHint = 64;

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
        for (const auto atom : {XCB_ATOM_WM_NAME, XCB_ATOM_WM_CLASS, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_HINTS}) {
            property(atom);
        }
        for (const auto atom : {Atom::_NET_WM_NAME, Atom::_KDE_NET_WM_DESKTOP_FILE, Atom::_KDE_NET_WM_COLOR_SCHEME, Atom::_GTK_APPLICATION_ID, Atom::WM_PROTOCOLS, Atom::_MOTIF_WM_HINTS,
                                Atom::_NET_WM_STATE, Atom::_NET_WM_ICON, Atom::_NET_WM_PID, Atom::_NET_STARTUP_ID, Atom::_NET_WM_DESKTOP}) {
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
        && name != atom(Atom::_NET_STARTUP_ID) && name != atom(Atom::_MOTIF_WM_HINTS) && name != atom(Atom::_NET_WM_WINDOW_TYPE) && name != atom(Atom::_NET_WM_STATE)) {
        return;
    }
    if (icon && m_iconPending) {
        m_iconDirty = true;
        return;
    }
    const auto query = xcb_get_property(m_manager.connection(), 0, m_xid, name, XCB_GET_PROPERTY_TYPE_ANY, 0, icon ? 1048576 : desktop ? 1 : 1024);
    m_iconPending |= icon;
    m_manager.await(query.sequence, [manager = &m_manager, xid = m_xid, generation = m_generation, name, icon](const void *data) {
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
        (name == XCB_ATOM_WM_NAME ? m_legacyTitle : m_title) = string();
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
    } else if (name == XCB_ATOM_WM_CLASS) {
        m_class.clear();
        if (reply.type == XCB_ATOM_STRING && reply.format == 8 && !reply.bytes_after) {
            auto text = bytes(reply);
            if (const size_t split = text.find('\0'); split != text.npos) {
                text.remove_prefix(split + 1);
                m_class = latin1(text.substr(0, text.find('\0')));
                for (char &ch : m_class) {
                    if (ch >= 'A' && ch <= 'Z') {
                        ch += 'a' - 'A';
                    }
                }
            }
        }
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
        setLimits();
    } else if (name == XCB_ATOM_WM_HINTS) {
        const auto value = words(reply, XCB_ATOM_WM_HINTS);
        m_input = value.size() < 2 || !(value[0] & 1) || value[1] != 0;
        if (!m_loaded && value.size() >= 3 && (value[0] & 2) && value[2] == 3) {
            m_wanted |= minimised;
        }
        setHints();
    } else if (name == atom(Atom::WM_PROTOCOLS)) {
        const auto protocols = words(reply, XCB_ATOM_ATOM);
        m_delete = std::ranges::find(protocols, atom(Atom::WM_DELETE_WINDOW)) != protocols.end();
        m_takeFocus = std::ranges::find(protocols, atom(Atom::WM_TAKE_FOCUS)) != protocols.end();
        setHints();
    } else if (name == atom(Atom::_MOTIF_WM_HINTS)) {
        const auto value = words(reply, atom(Atom::_MOTIF_WM_HINTS));
        m_decorate = value.size() < 3 || !(value[0] & 2) || value[2] != 0;
        setFraming();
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
    surface.paired(this);
    open();
}

void Window::unpair()
{
    if (XSurface *surface = std::exchange(m_surface, nullptr)) {
        surface->paired(nullptr);
    }
    if (m_window && m_manager.alive()) {
        m_manager.client().display().destroy(m_window);
    }
    m_window = 0;
    m_global = 0;
    m_configured = false;
    m_contentPlace.reset();
}

void Window::open()
{
    if (!m_surface || m_window || !m_loaded) {
        return;
    }
    Client &client = m_manager.client();
    m_window = client.display().allocate_id(kdp::ObjectType::window);
    if (!m_window) {
        client.fail("too many X windows");
        return;
    }
    client.display().listen(m_window, static_cast<kdp::WindowEvents *>(this));
    kdp::connection::create_window(client.channel(), Client::home, m_window, m_surface->surface().node(), 1);
    setTitle();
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
    sendIcon();
    sendColours();
    activateStartup();
    if (m_unmanaged || popupHint()) {
        kdp::window::set_place(client.channel(), m_window, m_x / m_manager.scale(), m_y / m_manager.scale());
    }
    for (uint32_t state : {maximised, fullscreen, minimised, above, below}) {
        if (m_wanted & state) {
            kdp::window::set_state(client.channel(), m_window, state, 1);
        }
    }
}

void Window::painted()
{
    Client &client = m_manager.client();
    const Extent dimensions = m_surface->surface().size();
    const float factor = m_manager.scale();
    kdp::transaction::set_size(client.change(), client.transaction(), m_surface->surface().node(), dimensions.width / factor, dimensions.height / factor);
}

void Window::rescale()
{
    setLimits();
    property(m_manager.atom(Atom::_NET_WM_ICON));
    if (!m_window) {
        return;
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
        kdp::window::set_title(m_manager.client().channel(), m_window, m_title.empty() ? m_legacyTitle : m_title);
    }
}

void Window::setApp()
{
    if (m_window) {
        kdp::window::set_app(m_manager.client().channel(), m_window, m_app.empty() ? (m_gtkApp.empty() ? m_class : m_gtkApp) : m_app);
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
        kdp::window::set_manner(m_manager.client().channel(), m_window, windowKind(), exactTrait | (m_modal ? modalTrait : 0u) | (m_unmanaged ? unmanagedTrait : 0u));
    }
}

void Window::setLimits()
{
    if (m_window) {
        const float factor = m_manager.scale();
        kdp::window::set_limits(m_manager.client().channel(), m_window,
                                m_limits[0] / factor, m_limits[1] / factor, m_limits[2] / factor, m_limits[3] / factor);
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
    kdp::window::set_hints(channel, m_window, popup | (level == 2 ? 0 : bareHint) | (skip ? (level == 2 ? 1 : 3) : 0));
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
        const bool framed = !m_unmanaged && m_decorate && std::ranges::find(framedKinds, windowKind()) != framedKinds.end();
        kdp::window::set_framed(m_manager.client().channel(), m_window, framed);
    }
}

void Window::setIcon(const xcb_get_property_reply_t &reply)
{
    auto data = words(reply, XCB_ATOM_CARDINAL);
    std::span<const uint32_t> best;
    const float target = std::clamp(48.f * m_manager.scale(), 1.f, 512.f);
    float nearest = std::numeric_limits<float>::infinity();
    while (data.size() >= 2) {
        const uint32_t width = data[0];
        const uint32_t height = data[1];
        const uint64_t pixels = uint64_t{width} * height;
        if (!pixels || pixels > data.size() - 2) {
            break;
        }
        const float distance = std::abs(static_cast<float>(std::min(width, height)) - target);
        if (width <= 512 && height <= 512 && (distance < nearest || (distance == nearest && pixels > best.size()))) {
            nearest = distance;
            best = data.subspan(2, pixels);
            m_iconWidth = width;
            m_iconHeight = height;
        }
        data = data.subspan(static_cast<size_t>(pixels) + 2);
    }
    if (best.empty()) {
        m_icon = {};
        sendIcon();
        return;
    }
    std::vector<uint32_t> pixels(best.begin(), best.end());
    for (uint32_t &pixel : pixels) {
        const uint32_t alpha = pixel >> 24;
        const auto component = [&](unsigned shift) { return ((((pixel >> shift) & 255) * alpha + 127) / 255) << shift; };
        pixel = (alpha << 24) | component(16) | component(8) | component(0);
    }
    m_icon = iconMemory(std::as_bytes(std::span(pixels)));
    sendIcon();
}

void Window::sendColours()
{
    if (m_window) {
        kdp::window::set_colours(m_manager.client().channel(), m_window, m_colours);
    }
}

void Window::sendIcon()
{
    if (!m_window) {
        return;
    }
    auto &channel = m_manager.client().channel();
    if (!m_icon) {
        kdp::window::set_icon(channel, m_window, "");
    } else if (auto memory = kdp::UniqueFd(fcntl(m_icon.get(), F_DUPFD_CLOEXEC, 3))) {
        kdp::window::set_icon_picture(channel, m_window, std::move(memory), m_iconWidth, m_iconHeight);
    }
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

void Window::state(uint32_t action, xcb_atom_t first, xcb_atom_t second)
{
    if (action > 2) {
        return;
    }
    const auto has = [&](Atom name) {
        return first == m_manager.atom(name) || second == m_manager.atom(name);
    };
    const auto value = [&](bool on) { return action == 2 ? !on : action == 1; };
    if (has(Atom::_NET_WM_STATE_MAXIMIZED_VERT) || has(Atom::_NET_WM_STATE_MAXIMIZED_HORZ)) {
        setState(maximised, value(m_wanted & maximised));
    }
    if (has(Atom::_NET_WM_STATE_FULLSCREEN)) {
        setState(fullscreen, value(m_wanted & fullscreen));
    }
    if (has(Atom::_NET_WM_STATE_HIDDEN)) {
        setState(minimised, value(m_wanted & minimised));
    }
    if (has(Atom::_NET_WM_STATE_ABOVE)) {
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
    if (has(Atom::_NET_WM_STATE_SKIP_TASKBAR)) {
        m_skip = value(m_skip);
        setHints();
        if (m_window) {
            publishState();
        }
    }
}

void Window::minimize()
{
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
    add(maximised, Atom::_NET_WM_STATE_MAXIMIZED_VERT);
    add(maximised, Atom::_NET_WM_STATE_MAXIMIZED_HORZ);
    add(fullscreen, Atom::_NET_WM_STATE_FULLSCREEN);
    add(minimised, Atom::_NET_WM_STATE_HIDDEN);
    add(above, Atom::_NET_WM_STATE_ABOVE);
    add(below, Atom::_NET_WM_STATE_BELOW);
    add(focused, Atom::_NET_WM_STATE_FOCUSED);
    add(demandsAttention, Atom::_NET_WM_STATE_DEMANDS_ATTENTION);
    if (m_modal) {
        values.push_back(m_manager.atom(Atom::_NET_WM_STATE_MODAL));
    }
    if (m_skip) {
        values.push_back(m_manager.atom(Atom::_NET_WM_STATE_SKIP_TASKBAR));
    }
    auto *xcb = m_manager.connection();
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_xid, m_manager.atom(Atom::_NET_WM_STATE), XCB_ATOM_ATOM, 32, values.size(), values.data());
    const xcb_atom_t state = m_manager.atom(Atom::WM_STATE);
    const uint32_t wmState[] = {hidden() ? 3u : 1u, XCB_WINDOW_NONE};
    xcb_change_property(xcb, XCB_PROP_MODE_REPLACE, m_xid, state, state, 32, 2, wmState);
}

void Window::sendProtocol(Atom protocol)
{
    xcb_client_message_event_t message{};
    message.response_type = XCB_CLIENT_MESSAGE;
    message.format = 32;
    message.window = m_xid;
    message.type = m_manager.atom(Atom::WM_PROTOCOLS);
    message.data.data32[0] = m_manager.atom(protocol);
    message.data.data32[1] = m_manager.timestamp();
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

void Window::activate(uint32_t timestamp)
{
    if (m_window) {
        kdp::window::request_x11_activation(m_manager.client().channel(), m_window, timestamp);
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
        kdp::connection::activate_layer(m_manager.client().channel(), Client::home, m_surface->surface().node(), std::exchange(m_startup, {}));
    }
}

void Window::close()
{
    if (m_unmanaged || popupHint()) {
        xcb_unmap_window(m_manager.connection(), m_xid);
    } else if (m_delete) {
        sendProtocol(Atom::WM_DELETE_WINDOW);
    } else {
        xcb_kill_client(m_manager.connection(), m_xid);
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
    const auto beside = [this](int32_t root, int16_t corner) {
        return std::clamp((static_cast<float>(root) - corner) / m_manager.scale(), -16384.0f, 16384.0f);
    };
    kdp::window::show_menu(m_manager.client().channel(), m_window, beside(rootX, m_x), beside(rootY, m_y));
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
    if (m_unmanaged || !(m_states & (maximised | fullscreen))) {
        m_geometryChanged |= request.value_mask & (XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT);
        if (request.value_mask & XCB_CONFIG_WINDOW_WIDTH) {
            m_width = std::max<uint16_t>(1, request.width);
        }
        if (request.value_mask & XCB_CONFIG_WINDOW_HEIGHT) {
            m_height = std::max<uint16_t>(1, request.height);
        }
        applyGeometry(request.value_mask & (XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_BORDER_WIDTH));
    }
    notifyGeometry();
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
    m_states = states;
    if (m_configured) {
        m_wanted = states;
    }
    m_configured = true;
    if (!m_unmanaged) {
        uint16_t mask = 0;
        const auto change = [&](float dp, uint16_t &current, uint16_t bit) {
            if (dp > 0) {
                const auto pixels = size(dp * m_manager.scale());
                if (current != pixels) {
                    current = pixels;
                    mask |= bit;
                }
            }
        };
        change(width, m_width, XCB_CONFIG_WINDOW_WIDTH);
        change(height, m_height, XCB_CONFIG_WINDOW_HEIGHT);
        applyGeometry(mask);
        publishState();
    }
    kdp::window::ack_configure(client.channel(), m_window, serial);
    m_surface->surface().applyCached();
    client.change();
    client.commit({}, hidden());
}

void Window::place(float x, float y)
{
    if (m_unmanaged) {
        return;
    }
    m_contentPlace = std::array{x, y};
    const int16_t left = coordinate(x * m_manager.scale());
    const int16_t top = coordinate(y * m_manager.scale());
    if (left != m_x || top != m_y) {
        m_x = left;
        m_y = top;
        applyGeometry(XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
    }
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
    if (const auto wanted = std::exchange(m_requestedDesktop, std::nullopt)) {
        m_manager.moveToDesktop(window, *wanted);
    }
    m_manager.restack();
}
}
