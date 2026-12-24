// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shell.h"
#include "input_method.h"

#include "seat.h"

#include <fcntl.h>

#include "bridge.h"
#include "kind.h"
#include "foreign.h"
#include "manner.h"
#include "patience.h"
#include "text.h"

#include <algorithm>
#include <cmath>
#include <xdg-decoration-unstable-v1-server.h>
#include <xdg-shell-server.h>

namespace bridge
{
namespace
{
enum Edge : uint32_t {
    Left = 1,
    Top = 2,
    Right = 4,
    Bottom = 8,
};

enum WindowState : uint32_t {
    Focused = 1,
    Maximised = 2,
    FullScreen = 4,
    Resizing = 8,
    Minimised = 16,
};

constexpr uint32_t normalWindow = 1;
constexpr uint32_t popupWindow = 2;
constexpr uint32_t allAdjusts = 63;
constexpr size_t mostUnanswered = 4096;

std::optional<uint32_t> edgesOf(uint32_t place)
{
    constexpr uint32_t known[] = {0, Top, Bottom, Left, Right, Left | Top, Left | Bottom, Right | Top, Right | Bottom};
    return place < std::size(known) ? std::optional(known[place]) : std::nullopt;
}

std::optional<uint32_t> resizeEdges(uint32_t edge)
{
    switch (edge) {
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP:
        return Top;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM:
        return Bottom;
    case XDG_TOPLEVEL_RESIZE_EDGE_LEFT:
        return Left;
    case XDG_TOPLEVEL_RESIZE_EDGE_RIGHT:
        return Right;
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT:
        return Top | Left;
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP_RIGHT:
        return Top | Right;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT:
        return Bottom | Left;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT:
        return Bottom | Right;
    default:
        return std::nullopt;
    }
}

int32_t whole(float value)
{
    return static_cast<int32_t>(std::lround(value));
}

class States
{
public:
    States()
    {
        wl_array_init(&m_array);
    }
    ~States()
    {
        wl_array_release(&m_array);
    }
    States(const States &) = delete;
    States &operator=(const States &) = delete;
    void add(uint32_t value)
    {
        if (void *place = wl_array_add(&m_array, sizeof(value))) {
            *static_cast<uint32_t *>(place) = value;
        }
    }
    wl_array *get()
    {
        return &m_array;
    }

private:
    wl_array m_array;
};
}

class Positioner
{
public:
    explicit Positioner(wl_resource *resource)
        : m_resource(resource)
    {
    }
    void set_size(int32_t width, int32_t height)
    {
        if (width < 1 || height < 1) {
            refuse("bad size");
            return;
        }
        m_wish.width = width;
        m_wish.height = height;
    }
    void set_anchor_rect(int32_t x, int32_t y, int32_t width, int32_t height)
    {
        if (width < 0 || height < 0) {
            refuse("bad rectangle");
            return;
        }
        m_wish.rect = Box::of(x, y, width, height);
    }
    void set_anchor(uint32_t anchor)
    {
        if (const std::optional<uint32_t> edges = edgesOf(anchor)) {
            m_wish.anchor = *edges;
        } else {
            refuse("bad anchor");
        }
    }
    void set_gravity(uint32_t gravity)
    {
        if (const std::optional<uint32_t> edges = edgesOf(gravity)) {
            m_wish.gravity = *edges;
        } else {
            refuse("bad gravity");
        }
    }
    void set_constraint_adjustment(uint32_t adjust)
    {
        m_wish.adjust = adjust & allAdjusts;
    }
    void set_offset(int32_t x, int32_t y)
    {
        m_wish.offsetX = x;
        m_wish.offsetY = y;
    }
    void set_reactive()
    {
    }
    void set_parent_size(int32_t, int32_t)
    {
    }
    void set_parent_configure(uint32_t)
    {
    }
    const Wish &wish() const
    {
        return m_wish;
    }
    bool complete() const
    {
        return m_wish.width > 0 && m_wish.rect;
    }

private:
    void refuse(const char *why)
    {
        wl_resource_post_error(m_resource, XDG_POSITIONER_ERROR_INVALID_INPUT, "%s", why);
    }

    wl_resource *m_resource;
    Wish m_wish;
};

class Toplevel : public Linked<Toplevel>
{
public:
    Toplevel(wl_resource *resource, ShellSurface &owner)
        : Linked(this)
        , m_resource(resource)
        , m_owner(owner.link())
    {
        owner.setToplevel(this);
    }
    ~Toplevel()
    {
        if (m_owner) {
            m_owner->shut();
            m_owner->setToplevel(nullptr);
        }
    }

    wl_resource *resource() const { return m_resource; }
    const std::string &title() const { return m_title; }
    const std::string &app() const { return m_app; }

    void set_parent(wl_resource *parent)
    {
        Toplevel *above = from<Toplevel>(parent);
        for (const Toplevel *at = above; at; at = at->m_parent.get()) {
            if (at == this) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ERROR_INVALID_PARENT, "a window cannot be its own parent");
                return;
            }
        }
        m_parent = above ? above->link() : Link<Toplevel>();
        sendParent();
    }
    void set_title(const char *title)
    {
        m_title = oneLine(cleaned(title));
        if (const uint32_t id = window()) {
            kdp::window::set_title(channel(), id, m_title);
        }
    }
    void set_app_id(const char *app)
    {
        m_app = cleaned(app);
        if (const uint32_t id = window()) {
            kdp::window::set_app(channel(), id, m_app);
        }
    }
    void show_window_menu(wl_resource *, uint32_t, int32_t x, int32_t y)
    {
        if (const uint32_t id = window()) {
            const Box corner = m_owner ? m_owner->geometry().value_or(Box{}) : Box{};
            const float across = static_cast<float>(x) - static_cast<float>(corner.left);
            const float along = static_cast<float>(y) - static_cast<float>(corner.top);
            kdp::window::show_menu(channel(), id, std::clamp(across, -16384.0f, 16384.0f), std::clamp(along, -16384.0f, 16384.0f));
        }
    }
    void move(wl_resource *, uint32_t serial)
    {
        if (const uint32_t id = window()) {
            kdp::window::begin_move(channel(), id, serial);
        }
    }
    void resize(wl_resource *, uint32_t serial, uint32_t edge)
    {
        const std::optional<uint32_t> edges = resizeEdges(edge);
        if (!edges) {
            if (edge != XDG_TOPLEVEL_RESIZE_EDGE_NONE) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ERROR_INVALID_RESIZE_EDGE, "bad edge");
            }
            return;
        }
        if (const uint32_t id = window()) {
            kdp::window::begin_resize(channel(), id, serial, *edges);
        }
    }
    void set_max_size(int32_t width, int32_t height)
    {
        limit(m_most, width, height);
    }
    void set_min_size(int32_t width, int32_t height)
    {
        limit(m_least, width, height);
    }
    void set_maximized()
    {
        ask(Maximised, true);
    }
    void unset_maximized()
    {
        ask(Maximised, false);
    }
    void set_fullscreen(wl_resource *)
    {
        ask(FullScreen, true);
    }
    void unset_fullscreen()
    {
        ask(FullScreen, false);
    }
    void set_minimized()
    {
        ask(Minimised, true);
    }

    bool commit()
    {
        const auto wrong = [](int32_t least, int32_t most) {
            return most > 0 && least > most;
        };
        if (wrong(m_least.width, m_most.width) || wrong(m_least.height, m_most.height)) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ERROR_INVALID_SIZE, "the smallest size is larger than the largest");
            return false;
        }
        const std::pair<Extent, Extent> limits{m_least, m_most};
        if (const uint32_t id = window(); id && limits != m_limits) {
            m_limits = limits;
            kdp::window::set_limits(channel(), id, static_cast<float>(m_least.width), static_cast<float>(m_least.height), static_cast<float>(m_most.width),
                                    static_cast<float>(m_most.height));
        }
        return true;
    }
    void opened()
    {
        m_limits = {};
        if (!m_title.empty()) {
            kdp::window::set_title(channel(), window(), m_title);
        }
        if (!m_app.empty()) {
            kdp::window::set_app(channel(), window(), m_app);
        }
        sendParent();
        for (const uint32_t state : {Maximised, FullScreen, Minimised}) {
            if (m_asked & state) {
                kdp::window::set_state(channel(), window(), state, 1);
            }
        }
        m_asked = 0;
    }
    void bounds(int32_t width, int32_t height)
    {
        m_room = {width, height};
    }
    void configure(int32_t width, int32_t height, uint32_t states)
    {
        const int version = wl_resource_get_version(m_resource);
        if (!std::exchange(m_greeted, true) && version >= XDG_TOPLEVEL_WM_CAPABILITIES_SINCE_VERSION) {
            States can;
            for (const uint32_t ability :
                 {XDG_TOPLEVEL_WM_CAPABILITIES_MAXIMIZE, XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN, XDG_TOPLEVEL_WM_CAPABILITIES_MINIMIZE}) {
                can.add(ability);
            }
            xdg_toplevel_send_wm_capabilities(m_resource, can.get());
        }
        if (version >= XDG_TOPLEVEL_CONFIGURE_BOUNDS_SINCE_VERSION) {
            xdg_toplevel_send_configure_bounds(m_resource, m_room.width, m_room.height);
        }
        States list;
        if (states & Focused) {
            list.add(XDG_TOPLEVEL_STATE_ACTIVATED);
        }
        if (states & Maximised) {
            list.add(XDG_TOPLEVEL_STATE_MAXIMIZED);
        }
        if (states & FullScreen) {
            list.add(XDG_TOPLEVEL_STATE_FULLSCREEN);
        }
        if (states & Resizing) {
            list.add(XDG_TOPLEVEL_STATE_RESIZING);
        }
        if (states & Minimised && version >= XDG_TOPLEVEL_STATE_SUSPENDED_SINCE_VERSION) {
            list.add(XDG_TOPLEVEL_STATE_SUSPENDED);
        }
        xdg_toplevel_send_configure(m_resource, width, height, list.get());
    }
    void close()
    {
        xdg_toplevel_send_close(m_resource);
    }
    ShellSurface *owner() const
    {
        return m_owner.get();
    }

    bool decorated = false;

private:
    uint32_t window() const
    {
        return m_owner ? m_owner->window() : 0;
    }
    kdp::Channel &channel() const
    {
        return m_owner->client().channel();
    }
    void limit(Extent &which, int32_t width, int32_t height)
    {
        if (width < 0 || height < 0) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ERROR_INVALID_SIZE, "bad size");
            return;
        }
        which = {std::min(width, farthest), std::min(height, farthest)};
    }
    void ask(uint32_t state, bool wanted)
    {
        if (const uint32_t id = window()) {
            kdp::window::set_state(channel(), id, state, wanted);
        } else if (wanted) {
            m_asked |= state;
        } else {
            m_asked &= ~state;
        }
    }
public:
    void sendParent()
    {
        const uint32_t id = window();
        const auto surface = m_owner ? m_owner->surface() : Link<Surface>();
        const auto foreign = m_parent || !surface ? std::string() : m_owner->client().bridge().foreign().parentOf(*surface.get());
        if (id && !foreign.empty()) {
            kdp::window::join(channel(), id, foreign);
        } else if (id) {
            kdp::window::set_parent(channel(), id, m_parent ? m_parent->window() : 0);
        }
    }

private:
    static constexpr int32_t farthest = 1 << 20;
    wl_resource *m_resource;
    Link<ShellSurface> m_owner;
    Link<Toplevel> m_parent;
    std::string m_title;
    std::string m_app;
    Extent m_least;
    Extent m_most;
    std::pair<Extent, Extent> m_limits;
    uint32_t m_asked = 0;
    Extent m_room;
    bool m_greeted = false;
};

class Popup
{
public:
    Popup(wl_resource *resource, ShellSurface &owner, ShellSurface *parent, const Wish &wish)
        : m_resource(resource)
        , m_owner(owner.link())
        , m_parent(parent ? parent->surface() : Link<Surface>())
        , m_wish(wish)
    {
        owner.setPopup(this);
    }
    ~Popup()
    {
        if (m_owner) {
            m_owner->setPopup(nullptr);
            m_owner->shut();
        }
    }

    void grab(wl_resource *, uint32_t)
    {
        if (m_owner && m_owner->window()) {
            wl_resource_post_error(m_resource, XDG_POPUP_ERROR_INVALID_GRAB, "the popup is open already");
            return;
        }
        m_grab = true;
    }
    void reposition(wl_resource *positioner, uint32_t token)
    {
        const Positioner *wanted = from<Positioner>(positioner);
        if (!wanted->complete()) {
            if (m_owner) {
                m_owner->postShellError(XDG_WM_BASE_ERROR_INVALID_POSITIONER, "the positioner is not complete");
            }
            return;
        }
        m_wish = wanted->wish();
        if (m_owner && m_owner->window()) {
            m_tokens.push_back(token);
            place();
        }
    }

    bool hasParent() const
    {
        return parentWindow() != 0;
    }
    void setParent(Surface &parent)
    {
        m_parent = parent.link();
    }
    void place()
    {
        const Box &rect = *m_wish.rect;
        kdp::window::set_popup(m_owner->client().channel(), m_owner->window(), parentWindow(), m_grab, static_cast<float>(rect.left),
                               static_cast<float>(rect.top), static_cast<float>(rect.width()), static_cast<float>(rect.height()), m_wish.anchor, m_wish.gravity,
                               static_cast<float>(m_wish.offsetX), static_cast<float>(m_wish.offsetY), m_wish.adjust, static_cast<float>(m_wish.width),
                               static_cast<float>(m_wish.height));
    }
    void placed(float x, float y)
    {
        m_x = whole(x);
        m_y = whole(y);
        if (!m_tokens.empty()) {
            xdg_popup_send_repositioned(m_resource, m_tokens.front());
            m_tokens.pop_front();
        }
    }
    void configure(int32_t width, int32_t height)
    {
        xdg_popup_send_configure(m_resource, m_x, m_y, width, height);
    }
    void close()
    {
        xdg_popup_send_popup_done(m_resource);
    }

private:
    uint32_t parentWindow() const
    {
        return m_parent && m_parent->role() ? m_parent->role()->window() : 0;
    }

    wl_resource *m_resource;
    Link<ShellSurface> m_owner;
    Link<Surface> m_parent;
    Wish m_wish;
    bool m_grab = false;
    int32_t m_x = 0;
    int32_t m_y = 0;
    std::deque<uint32_t> m_tokens;
};

class Decoration
{
public:
    Decoration(wl_resource *resource, Toplevel &toplevel)
        : m_resource(resource)
        , m_toplevel(toplevel.link())
    {
        toplevel.decorated = true;
        answer(true);
    }
    ~Decoration()
    {
        if (m_toplevel) {
            m_toplevel->decorated = false;
            tell(std::nullopt);
        }
    }
    void set_mode(uint32_t mode)
    {
        answer(mode != ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
    }
    void unset_mode()
    {
        answer(true);
    }

private:
    void tell(std::optional<bool> wanted)
    {
        if (ShellSurface *owner = m_toplevel ? m_toplevel->owner() : nullptr; owner && owner->surface()) {
            owner->surface()->setFraming(wanted, &Framing::modern);
        }
    }
    void answer(bool wanted)
    {
        const bool framed = wanted && Client::of(m_resource).bridge().framesWindows();
        tell(framed);
        zxdg_toplevel_decoration_v1_send_configure(m_resource, framed ? ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE : ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
        if (m_toplevel && m_toplevel->owner()) {
            m_toplevel->owner()->configureAgain();
        }
    }

    wl_resource *m_resource;
    Link<Toplevel> m_toplevel;
};

namespace
{
const struct xdg_positioner_interface positionerCalls = {
    .destroy = letGo,
    .set_size = on<&Positioner::set_size>,
    .set_anchor_rect = on<&Positioner::set_anchor_rect>,
    .set_anchor = on<&Positioner::set_anchor>,
    .set_gravity = on<&Positioner::set_gravity>,
    .set_constraint_adjustment = on<&Positioner::set_constraint_adjustment>,
    .set_offset = on<&Positioner::set_offset>,
    .set_reactive = on<&Positioner::set_reactive>,
    .set_parent_size = on<&Positioner::set_parent_size>,
    .set_parent_configure = on<&Positioner::set_parent_configure>,
};

const struct xdg_wm_base_interface shellCalls = {
    .destroy = on<&Shell::destroy>,
    .create_positioner = on<&Shell::create_positioner>,
    .get_xdg_surface = on<&Shell::get_xdg_surface>,
    .pong = on<&Shell::pong>,
};

const struct xdg_surface_interface surfaceCalls = {
    .destroy = on<&ShellSurface::destroy>,
    .get_toplevel = on<&ShellSurface::get_toplevel>,
    .get_popup = on<&ShellSurface::get_popup>,
    .set_window_geometry = on<&ShellSurface::set_window_geometry>,
    .ack_configure = on<&ShellSurface::ack_configure>,
};

const struct xdg_toplevel_interface toplevelCalls = {
    .destroy = letGo,
    .set_parent = on<&Toplevel::set_parent>,
    .set_title = on<&Toplevel::set_title>,
    .set_app_id = on<&Toplevel::set_app_id>,
    .show_window_menu = on<&Toplevel::show_window_menu>,
    .move = on<&Toplevel::move>,
    .resize = on<&Toplevel::resize>,
    .set_max_size = on<&Toplevel::set_max_size>,
    .set_min_size = on<&Toplevel::set_min_size>,
    .set_maximized = on<&Toplevel::set_maximized>,
    .unset_maximized = on<&Toplevel::unset_maximized>,
    .set_fullscreen = on<&Toplevel::set_fullscreen>,
    .unset_fullscreen = on<&Toplevel::unset_fullscreen>,
    .set_minimized = on<&Toplevel::set_minimized>,
};

const struct xdg_popup_interface popupCalls = {
    .destroy = letGo,
    .grab = on<&Popup::grab>,
    .reposition = on<&Popup::reposition>,
};

const struct zxdg_toplevel_decoration_v1_interface decorationCalls = {
    .destroy = letGo,
    .set_mode = on<&Decoration::set_mode>,
    .unset_mode = on<&Decoration::unset_mode>,
};

const struct zxdg_decoration_manager_v1_interface decorationManagerCalls = {
    .destroy = letGo,
    .get_toplevel_decoration =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *target) {
            Toplevel *toplevel = from<Toplevel>(target);
            wl_resource *resource = wl_resource_create(client, &zxdg_toplevel_decoration_v1_interface, wl_resource_get_version(manager), id);
            if (!resource) {
                wl_client_post_no_memory(client);
            } else if (toplevel->decorated) {
                wl_resource_post_error(resource, ZXDG_TOPLEVEL_DECORATION_V1_ERROR_ALREADY_CONSTRUCTED, "the window has a decoration object");
            } else {
                wl_resource_set_implementation(resource, &decorationCalls, new Decoration(resource, *toplevel), discard<Decoration>);
            }
        },
};
}

void Shell::announce(wl_display *display)
{
    wl_global_create(display, &xdg_wm_base_interface, 6, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        make<Shell>(client, xdg_wm_base_interface, &shellCalls, static_cast<int>(version), id);
    });
    wl_global_create(display, &zxdg_decoration_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zxdg_decoration_manager_v1_interface, &decorationManagerCalls, static_cast<int>(version), id);
    });
}

Shell::Shell(wl_resource *resource)
    : Linked(this)
    , m_resource(resource)
{
}

void Shell::destroy()
{
    if (surfaces > 0) {
        wl_resource_post_error(m_resource, XDG_WM_BASE_ERROR_DEFUNCT_SURFACES, "there are surfaces left");
        return;
    }
    wl_resource_destroy(m_resource);
}

void Shell::create_positioner(uint32_t id)
{
    make<Positioner>(wl_resource_get_client(m_resource), xdg_positioner_interface, &positionerCalls, wl_resource_get_version(m_resource), id);
}

void Shell::get_xdg_surface(uint32_t id, wl_resource *target)
{
    Surface &surface = *from<Surface>(target);
    if (surface.role() || (surface.kind() != RoleKind::None && surface.kind() != RoleKind::Toplevel && surface.kind() != RoleKind::Popup)) {
        wl_resource_post_error(m_resource, XDG_WM_BASE_ERROR_ROLE, "the surface has another role");
        return;
    }
    if (surface.content() || (surface.pending().image && *surface.pending().image)) {
        wl_resource_post_error(m_resource, XDG_WM_BASE_ERROR_INVALID_SURFACE_STATE, "the surface has a buffer already");
        return;
    }
    make<ShellSurface>(wl_resource_get_client(m_resource), xdg_surface_interface, &surfaceCalls, wl_resource_get_version(m_resource), id, *this, surface);
}

void Shell::hangPopup(wl_resource *popup, Surface &parent)
{
    if (Popup *hung = from<Popup>(popup)) {
        hung->setParent(parent);
    }
}

void Shell::pong(uint32_t serial)
{
    for (const Surface *surface : Client::of(m_resource).surfaces) {
        if (surface->kind() == RoleKind::Toplevel && surface->role()) {
            static_cast<ShellSurface *>(surface->role())->answered(serial);
        }
    }
}

wl_resource *Shell::resource() const
{
    return m_resource;
}

ShellSurface::ShellSurface(wl_resource *resource, Shell &shell, Surface &surface)
    : Linked(this)
    , m_resource(resource)
    , m_client(surface.client())
    , m_shell(shell.link())
    , m_surface(surface.link())
{
    ++shell.surfaces;
    surface.setRole(this);
}

ShellSurface::~ShellSurface()
{
    if (m_shell) {
        --m_shell->surfaces;
    }
    shut();
    if (m_surface) {
        m_surface->setRole(nullptr);
    }
}

void ShellSurface::destroy()
{
    if (m_toplevel || m_popup) {
        wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_DEFUNCT_ROLE_OBJECT, "the window object is still there");
        return;
    }
    wl_resource_destroy(m_resource);
}

void ShellSurface::get_toplevel(uint32_t id)
{
    if (m_toplevel || m_popup) {
        wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_ALREADY_CONSTRUCTED, "the surface is a window already");
        return;
    }
    if (m_surface && !m_surface->take(RoleKind::Toplevel)) {
        postShellError(XDG_WM_BASE_ERROR_ROLE, "the surface was a popup");
        return;
    }
    make<Toplevel>(m_client.wayland(), xdg_toplevel_interface, &toplevelCalls, wl_resource_get_version(m_resource), id, *this);
}

void ShellSurface::get_popup(uint32_t id, wl_resource *parent, wl_resource *positioner)
{
    const Positioner *wanted = from<Positioner>(positioner);
    if (m_toplevel || m_popup) {
        wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_ALREADY_CONSTRUCTED, "the surface is a window already");
        return;
    }
    if (!wanted->complete()) {
        postShellError(XDG_WM_BASE_ERROR_INVALID_POSITIONER, "the positioner is not complete");
        return;
    }
    if (m_surface && !m_surface->take(RoleKind::Popup)) {
        postShellError(XDG_WM_BASE_ERROR_ROLE, "the surface was a window");
        return;
    }
    make<Popup>(m_client.wayland(), xdg_popup_interface, &popupCalls, wl_resource_get_version(m_resource), id, *this, from<ShellSurface>(parent),
                wanted->wish());
}

void ShellSurface::set_window_geometry(int32_t x, int32_t y, int32_t width, int32_t height)
{
    if (width <= 0 || height <= 0) {
        if (wl_resource_get_version(m_resource) >= 6) {
            wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_INVALID_SIZE, "bad size");
        }
        return;
    }
    m_geometryPending = Box::of(x, y, width, height);
}

void ShellSurface::ack_configure(uint32_t serial)
{
    const auto at = std::ranges::find(m_sent, serial);
    if (at == m_sent.end()) {
        wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_INVALID_SERIAL, "no configure with this serial");
        return;
    }
    m_sent.erase(m_sent.begin(), at + 1);
    m_answered = true;
    if (serial != m_forwarded) {
        m_answer = serial;
    }
}

bool ShellSurface::mayCommit(bool content)
{
    if (!m_toplevel && !m_popup) {
        if (content) {
            wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_NOT_CONSTRUCTED, "the surface is no window yet");
        }
        return !content;
    }
    if (content && (!m_window || !m_answered)) {
        wl_resource_post_error(m_resource, XDG_SURFACE_ERROR_UNCONFIGURED_BUFFER, "a buffer before the first configure");
        return false;
    }
    if (m_popup && !m_window && !m_popup->hasParent()) {
        postShellError(XDG_WM_BASE_ERROR_INVALID_POPUP_PARENT, "the popup has no open parent");
        return false;
    }
    if (!m_window) {
        open();
    }
    if (m_geometryPending) {
        m_geometry = std::exchange(m_geometryPending, std::nullopt);
    }
    return !m_toplevel || m_toplevel->commit();
}

void ShellSurface::open()
{
    m_window = m_client.display().allocate_id(kdp::ObjectType::window);
    kdp::connection::create_window(m_client.channel(), Client::home, m_window, m_surface->node(), m_toplevel ? normalWindow : popupWindow);
    m_client.display().listen(m_window, static_cast<kdp::WindowEvents *>(this));
    if (m_surface->manner || m_modal) {
        mannerChanged();
    }
    if (m_toplevel) {
        framingChanged();
        if (m_surface->manner) {
            m_surface->manner->tell(m_window);
        }
        m_toplevel->opened();
        if (!m_token.empty()) {
            kdp::window::share(m_client.channel(), m_window, m_token);
        }
        m_client.seat().drag().windowChanged(*m_surface.get());
        sendIcon();
        sendColours();
    } else {
        m_popup->place();
    }
}

void ShellSurface::shut()
{
    m_patience.reset();
    if (m_window) {
        m_client.display().destroy(std::exchange(m_window, 0));
        if (m_surface) {
            m_client.seat().drag().windowUnmapped(*m_surface.get());
        }
    }
    m_sent.clear();
    m_order.reset();
    m_states = 0;
    m_lastSent = 0;
    m_forwarded = 0;
    m_answer.reset();
    m_answered = false;
    m_shown = false;
    m_geometry.reset();
    m_size = {};
}

void ShellSurface::applied()
{
    if (m_pendingIcon) {
        m_icon = std::move(*m_pendingIcon);
        m_pendingIcon.reset();
        sendIcon();
    }
    if (!m_window) {
        return;
    }
    if (!m_surface->content()) {
        if (m_shown) {
            shut();
        }
        return;
    }
    const Box box = m_geometry.value_or(m_surface->bounds());
    m_surface->setOrigin(box.left, box.top);
    const Extent size{static_cast<int32_t>(box.width()), static_cast<int32_t>(box.height())};
    if (size != m_size) {
        m_size = size;
        kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_surface->node(), static_cast<float>(size.width), static_cast<float>(size.height));
    }
    if (m_answer) {
        m_forwarded = *std::exchange(m_answer, std::nullopt);
        kdp::window::ack_configure(m_client.channel(), m_window, m_forwarded);
    }
    m_shown = true;
}

bool ShellSurface::waits() const
{
    return false;
}

bool ShellSurface::hidden() const
{
    return m_states & Minimised;
}

void ShellSurface::surfaceGone()
{
    shut();
}

wl_resource *ShellSurface::resource() const
{
    return m_resource;
}

Client &ShellSurface::client() const
{
    return m_client;
}

void ShellSurface::number(uint32_t window)
{
    m_number = window;
}

const std::string &ShellSurface::token()
{
    if (m_token.empty()) {
        m_token = newHandle();
        if (m_window) {
            kdp::window::share(m_client.channel(), m_window, m_token);
        }
    }
    return m_token;
}

void ShellSurface::parentChanged()
{
    if (m_toplevel) {
        m_toplevel->sendParent();
    }
}

uint32_t ShellSurface::number() const
{
    return m_number;
}

uint32_t ShellSurface::window() const
{
    return m_window;
}

void ShellSurface::framingChanged()
{
    if (m_window && m_toplevel && m_surface) {
        kdp::window::set_framed(m_client.channel(), m_window, m_surface->framed() ? 1 : 0);
    }
}

void ShellSurface::mannerChanged()
{
    if (m_window && m_surface) {
        kdp::window::set_manner(m_client.channel(), m_window, m_surface->manner ? m_surface->manner->windowKind() : uint32_t{NormalKind}, m_modal ? modalTrait : 0);
    }
}

void ShellSurface::setModal(bool modal)
{
    if (std::exchange(m_modal, modal) != modal) {
        mannerChanged();
    }
}

Link<Surface> ShellSurface::surface() const
{
    return m_surface;
}

wl_resource *ShellSurface::toplevelResource() const
{
    return m_toplevel ? m_toplevel->resource() : nullptr;
}

ShellSurface *ShellSurface::fromToplevel(wl_resource *resource)
{
    auto *top = from<Toplevel>(resource);
    return top ? top->owner() : nullptr;
}

void ShellSurface::stageIcon(std::shared_ptr<WindowIcon> icon)
{
    m_pendingIcon = std::move(icon);
}

void ShellSurface::coloursChanged()
{
    sendColours();
}

void ShellSurface::sendColours()
{
    if (m_window && m_toplevel && m_surface) {
        kdp::window::set_colours(m_client.channel(), m_window, m_surface->colours());
    }
}

void ShellSurface::sendIcon()
{
    if (!m_window || !m_toplevel) {
        return;
    }
    auto &channel = m_client.channel();
    kdp::window::set_icon(channel, m_window, m_icon ? std::string_view(m_icon->name) : std::string_view{});
    if (m_icon && m_icon->pictures) {
        if (kdp::UniqueFd copy = m_icon->pictures->copy()) {
            kdp::window::set_icon_pictures(channel, m_window, std::move(copy), m_icon->pictures->shapes());
        }
    }
}

void ShellSurface::setToplevel(Toplevel *toplevel)
{
    m_toplevel = toplevel;
}

void ShellSurface::setPopup(Popup *popup)
{
    m_popup = popup;
}

void ShellSurface::configureAgain()
{
    if (m_lastSent) {
        send(m_lastSent);
    }
}

void ShellSurface::postShellError(uint32_t code, const char *why) const
{
    wl_resource_post_error(m_shell ? m_shell->resource() : m_resource, code, "%s", why);
}

void ShellSurface::send(uint32_t serial)
{
    if (m_sent.size() >= mostUnanswered) {
        m_client.fail("too many configures without an answer");
        return;
    }
    m_sent.push_back(serial);
    m_lastSent = serial;
    xdg_surface_send_configure(m_resource, serial);
}

void ShellSurface::configure(uint32_t serial, float width, float height, uint32_t states, float scale)
{
    const uint32_t before = std::exchange(m_states, states);
    if (m_surface) {
        m_surface->prefer(scale);
    }
    if (m_popup) {
        m_popup->configure(whole(width), whole(height));
        send(serial);
    } else if (!std::exchange(m_order, Order{serial, whole(width), whole(height)})) {
        m_client.afterReading([self = link()] {
            if (self) {
                self->pass();
            }
        });
    }
    if (states & Focused && !(before & Focused)) {
        ping(false);
    }
}

void ShellSurface::pass()
{
    const auto order = std::exchange(m_order, std::nullopt);
    if (order && m_toplevel) {
        m_toplevel->configure(order->width, order->height, m_states);
        send(order->serial);
    }
}

void ShellSurface::ping(bool closing)
{
    Bridge &bridge = m_client.bridge();
    if (!m_toplevel || !m_window || !m_shell || bridge.forbearance.limit.count() <= 0) {
        return;
    }
    if (!m_patience) {
        m_patience = std::make_unique<Patience>(bridge, [this](bool responding) {
            kdp::window::set_state(m_client.channel(), m_window, notResponding, responding ? 0 : 1);
        }, [this](uint32_t) {
            Suspect suspect;
            pid_t process = 0;
            wl_client_get_credentials(m_client.wayland(), &process, nullptr, nullptr);
            suspect.process = static_cast<uint32_t>(std::max(process, 0));
            suspect.title = m_toplevel->title();
            suspect.app = m_toplevel->app();
            suspect.handle = m_surface ? m_client.bridge().foreign().share(*m_surface.get()) : std::string{};
            return suspect;
        });
    }
    const uint32_t sign = wl_display_next_serial(bridge.wayland());
    xdg_wm_base_send_ping(m_shell->resource(), sign);
    m_patience->expect(sign, closing);
}

void ShellSurface::answered(uint32_t sign)
{
    if (m_patience) {
        m_patience->heard(sign);
    }
}

void ShellSurface::close()
{
    if (m_toplevel) {
        ping(true);
        m_toplevel->close();
    } else if (m_popup) {
        m_popup->close();
    }
}

void ShellSurface::kill()
{
    m_client.kill();
}

void ShellSurface::bounds(float width, float height)
{
    if (m_toplevel) {
        m_toplevel->bounds(whole(width), whole(height));
    }
}

void ShellSurface::screens(uint32_t home, uint32_t main, std::span<const std::byte> all)
{
    if (m_surface) {
        m_surface->setScreens(Whereabouts::of(home, main, all));
    }
}

void ShellSurface::placed(float x, float y)
{
    m_screenPosition = std::pair{x, y};
    if (m_surface) {
        m_client.bridge().inputMethod().positionChanged(*m_surface.get());
    }
    if (m_popup) {
        m_popup->placed(x, y);
    }
}
}
