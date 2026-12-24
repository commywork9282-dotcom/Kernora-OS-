// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "layer.h"

#include "bridge.h"
#include "kde-screen-edge-v1-server.h"
#include "kind.h"
#include "shell.h"
#include "text.h"
#include "wlr-layer-shell-unstable-v1-server.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>

namespace bridge
{
namespace
{
constexpr uint32_t dockedWindow = 16;
constexpr uint32_t normalLevel = 2;
constexpr uint32_t outlineHint = 128;
constexpr uint32_t aboveLevel = 3;
constexpr uint32_t neverKeys = 0;
constexpr uint32_t clickKeys = 1;
constexpr uint32_t alwaysKeys = 2;
constexpr uint32_t allAnchors = 15;
constexpr uint32_t across = ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
constexpr uint32_t along = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
constexpr size_t mostUnanswered = 256;
constexpr uint32_t largest = 1 << 16;
constexpr std::array<uint32_t, 4> levelOfLayer = {0, 1, 3, 9};
struct Scope {
    std::string_view name;
    uint32_t level;
    WindowKind kind;
};
constexpr std::array<Scope, 11> scopes = {{
    {"desktop", 0, DesktopKind},
    {"dock", 3, DockKind},
    {"dialog", normalLevel, DialogKind},
    {"splash", normalLevel, SplashKind},
    {"utility", normalLevel, UtilityKind},
    {"notification", 4, NotificationKind},
    {"tooltip", 6, TooltipKind},
    {"crititical-notification", 7, CriticalNotificationKind},
    {"on-screen-display", 8, OnScreenDisplayKind},
    {"kwin-outline", normalLevel, DragIconKind},
    {"kwin-scene", 9, ToolbarKind},
}};

const Scope *scopeOf(std::string name)
{
    for (char &letter : name) {
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + 'a' - 'A') : letter;
    }
    const auto known = std::ranges::find(scopes, std::string_view(name), &Scope::name);
    return known == scopes.end() ? nullptr : &*known;
}

uint32_t edges(uint32_t anchor)
{
    return (anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT ? 1u : 0u) | (anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP ? 2u : 0u)
        | (anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT ? 4u : 0u) | (anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM ? 8u : 0u);
}

const struct zwlr_layer_surface_v1_interface surfaceCalls = {
    .set_size = on<&LayerSurface::set_size>,
    .set_anchor = on<&LayerSurface::set_anchor>,
    .set_exclusive_zone = on<&LayerSurface::set_exclusive_zone>,
    .set_margin = on<&LayerSurface::set_margin>,
    .set_keyboard_interactivity = on<&LayerSurface::set_keyboard_interactivity>,
    .get_popup = on<&LayerSurface::get_popup>,
    .ack_configure = on<&LayerSurface::ack_configure>,
    .destroy = letGo,
    .set_layer = on<&LayerSurface::set_layer>,
    .set_exclusive_edge = on<&LayerSurface::set_exclusive_edge>,
};

void getSurface(wl_client *client, wl_resource *shell, uint32_t id, wl_resource *target, wl_resource *output, uint32_t layer, const char *scope)
{
    auto *surface = from<Surface>(target);
    if (surface->role() || !surface->take(RoleKind::Layer)) {
        wl_resource_post_error(shell, ZWLR_LAYER_SHELL_V1_ERROR_ROLE, "the surface has a role");
        return;
    }
    if (surface->content() || surface->pending().image) {
        wl_resource_post_error(shell, ZWLR_LAYER_SHELL_V1_ERROR_ALREADY_CONSTRUCTED, "the surface has a buffer");
        return;
    }
    if (layer >= levelOfLayer.size()) {
        wl_resource_post_error(shell, ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER, "no such layer");
        return;
    }
    const Output *screen = from<Output>(output);
    make<LayerSurface>(client, zwlr_layer_surface_v1_interface, &surfaceCalls, wl_resource_get_version(shell), id, *surface, screen ? screen->screen().name : 0,
                       layer, scope);
}

const struct zwlr_layer_shell_v1_interface shellCalls = {
    .get_layer_surface = getSurface,
    .destroy = letGo,
};

class AutoHideEdge
{
public:
    AutoHideEdge(wl_resource *resource, LayerSurface &layer, uint32_t border)
        : m_layer(layer.link()), m_border(border)
    {
        layer.setScreenEdge(resource);
    }

    ~AutoHideEdge()
    {
        if (m_layer) {
            m_layer->hideAtEdge(0);
            m_layer->setScreenEdge(nullptr);
        }
    }

    void activate()
    {
        if (m_layer) {
            m_layer->hideAtEdge(m_border);
        }
    }

    void deactivate()
    {
        if (m_layer) {
            m_layer->hideAtEdge(0);
        }
    }

private:
    Link<LayerSurface> m_layer;
    uint32_t m_border;
};

const struct kde_auto_hide_screen_edge_v1_interface edgeCalls = {
    .destroy = letGo,
    .deactivate = on<&AutoHideEdge::deactivate>,
    .activate = on<&AutoHideEdge::activate>,
};

void getEdge(wl_client *client, wl_resource *manager, uint32_t id, uint32_t border, wl_resource *target)
{
    constexpr std::array<uint32_t, 4> borders{2, 8, 1, 4};
    if (!border || border > borders.size()) {
        wl_resource_post_error(manager, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_INVALID_BORDER, "invalid screen border");
        return;
    }
    const auto *surface = from<Surface>(target);
    auto *layer = surface ? dynamic_cast<LayerSurface *>(surface->role()) : nullptr;
    if (!layer) {
        wl_resource_post_error(manager, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_INVALID_ROLE, "screen edges require a layer surface");
        return;
    }
    if (layer->hasScreenEdge()) {
        wl_resource_post_error(manager, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED, "this layer surface already has a screen edge");
        return;
    }
    make<AutoHideEdge>(client, kde_auto_hide_screen_edge_v1_interface, &edgeCalls, 1, id, *layer, borders[border - 1]);
}

const struct kde_screen_edge_manager_v1_interface edgeManagerCalls = {
    .destroy = letGo,
    .get_auto_hide_screen_edge = getEdge,
};
}

void LayerSurface::announce(wl_display *display)
{
    wl_global_create(display, &zwlr_layer_shell_v1_interface, 5, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zwlr_layer_shell_v1_interface, &shellCalls, static_cast<int>(version), id);
    });
    wl_global_create(display, &kde_screen_edge_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, kde_screen_edge_manager_v1_interface, &edgeManagerCalls, static_cast<int>(version), id);
    });
}

LayerSurface::LayerSurface(wl_resource *resource, Surface &surface, uint32_t output, uint32_t layer, const char *scope)
    : Linked(this)
    , m_resource(resource)
    , m_client(surface.client())
    , m_surface(surface.link())
    , m_output(output)
    , m_scope(cleaned(scope))
{
    m_pending.layer = layer;
    surface.setRole(this);
}

LayerSurface::~LayerSurface()
{
    shut();
    if (m_surface) {
        m_surface->setRole(nullptr);
    }
}

void LayerSurface::set_size(uint32_t width, uint32_t height)
{
    m_pending.width = std::min(width, largest);
    m_pending.height = std::min(height, largest);
}

void LayerSurface::set_anchor(uint32_t anchor)
{
    if (anchor > allAnchors) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_ANCHOR, "bad anchor");
        return;
    }
    m_pending.anchor = anchor;
}

void LayerSurface::set_exclusive_zone(int32_t zone)
{
    m_pending.zone = std::clamp(zone, -1, static_cast<int32_t>(largest));
}

void LayerSurface::set_margin(int32_t top, int32_t right, int32_t bottom, int32_t left)
{
    const auto kept = [](int32_t margin) {
        return std::clamp(margin, -static_cast<int32_t>(largest), static_cast<int32_t>(largest));
    };
    m_pending.top = kept(top);
    m_pending.right = kept(right);
    m_pending.bottom = kept(bottom);
    m_pending.left = kept(left);
}

void LayerSurface::set_keyboard_interactivity(uint32_t mode)
{
    const bool modern = wl_resource_get_version(m_resource) >= ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND_SINCE_VERSION;
    if (modern && mode > ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_KEYBOARD_INTERACTIVITY, "bad keyboard mode");
        return;
    }
    m_pending.keys = mode;
}

void LayerSurface::get_popup(wl_resource *popup)
{
    if (m_surface) {
        Shell::hangPopup(popup, *m_surface.get());
    }
}

void LayerSurface::ack_configure(uint32_t serial)
{
    const auto at = std::ranges::find(m_sent, serial);
    if (at == m_sent.end()) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SURFACE_STATE, "no configure with this serial");
        return;
    }
    m_sent.erase(m_sent.begin(), at + 1);
    m_answered = true;
    m_answer = serial;
}

void LayerSurface::set_layer(uint32_t layer)
{
    if (layer >= levelOfLayer.size()) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER, "no such layer");
        return;
    }
    m_pending.layer = layer;
}

void LayerSurface::set_exclusive_edge(uint32_t edge)
{
    if (edge != 0 && edge != 1 && edge != 2 && edge != 4 && edge != 8) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_EXCLUSIVE_EDGE, "bad edge");
        return;
    }
    m_pending.edge = edge;
}

bool LayerSurface::mayCommit(bool content)
{
    if ((m_pending.width == 0 && (m_pending.anchor & across) != across) || (m_pending.height == 0 && (m_pending.anchor & along) != along)) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SIZE, "a size of 0 needs both edges");
        return false;
    }
    if (m_pending.edge & ~m_pending.anchor) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_EXCLUSIVE_EDGE, "the edge is not an anchor");
        return false;
    }
    if (content && (!m_window || !m_answered)) {
        wl_resource_post_error(m_resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SURFACE_STATE, "a buffer before the first configure");
        return false;
    }
    if (!m_window) {
        open();
    } else if (m_pending != m_dock) {
        tell();
    }
    return true;
}

void LayerSurface::open()
{
    m_window = m_client.display().allocate_id(kdp::ObjectType::window);
    kdp::connection::create_window(m_client.channel(), Client::home, m_window, m_surface->node(), dockedWindow);
    m_client.display().listen(m_window, static_cast<kdp::WindowEvents *>(this));
    const Scope *known = scopeOf(m_scope);
    kdp::window::set_hints(m_client.channel(), m_window, (known && known->kind == DesktopKind ? 17u : known && known->kind != DialogKind ? 19u : 3u) | (known && known->kind == DragIconKind ? outlineHint : 0u));
    kdp::window::set_manner(m_client.channel(), m_window, known ? known->kind : NormalKind, m_scope == "kwin-base" ? asideTrait : 0);
    m_dock.reset();
    tell();
    if (m_hideEdge) {
        kdp::window::set_screen_edge(m_client.channel(), m_window, std::exchange(m_hideEdge, 0));
    }
}

bool LayerSurface::hasScreenEdge() const
{
    return m_screenEdge != nullptr;
}

void LayerSurface::setScreenEdge(wl_resource *resource)
{
    m_screenEdge = resource;
}

void LayerSurface::hideAtEdge(uint32_t edge)
{
    if (m_window) {
        kdp::window::set_screen_edge(m_client.channel(), m_window, edge);
        m_client.flush();
    } else {
        m_hideEdge = edge;
    }
}

uint32_t LayerSurface::level() const
{
    const Scope *known = scopeOf(m_scope);
    return known ? known->level : levelOfLayer[m_dock->layer];
}

void LayerSurface::tell()
{
    const std::optional<Dock> before = std::exchange(m_dock, m_pending);
    const Dock &dock = *m_dock;
    kdp::Channel &channel = m_client.channel();
    if (!before || before->layer != dock.layer) {
        kdp::window::set_level(channel, m_window, level());
    }
    if (!before || before->keys != dock.keys || before->layer != dock.layer) {
        const uint32_t wanted = levelOfLayer[dock.layer] >= aboveLevel ? alwaysKeys : clickKeys;
        kdp::window::set_keys(channel, m_window, dock.keys ? wanted : neverKeys);
    }
    kdp::window::set_dock(channel, m_window, m_output, edges(dock.anchor), static_cast<float>(dock.width), static_cast<float>(dock.height), static_cast<float>(dock.left),
                          static_cast<float>(dock.top), static_cast<float>(dock.right), static_cast<float>(dock.bottom), static_cast<float>(dock.zone));
}

void LayerSurface::shut()
{
    if (m_window) {
        m_client.display().destroy(std::exchange(m_window, 0));
    }
    m_sent.clear();
    m_answer.reset();
    m_answered = false;
    m_shown = false;
    m_dock.reset();
    m_size = {};
}

void LayerSurface::applied()
{
    if (!m_window) {
        return;
    }
    if (!m_surface->content()) {
        if (m_shown) {
            shut();
        }
        return;
    }
    const Extent size = m_surface->size();
    if (size != m_size) {
        m_size = size;
        kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_surface->node(), static_cast<float>(size.width), static_cast<float>(size.height));
    }
    if (m_answer) {
        kdp::window::ack_configure(m_client.channel(), m_window, *std::exchange(m_answer, std::nullopt));
    }
    m_shown = true;
}

bool LayerSurface::waits() const
{
    return false;
}

bool LayerSurface::hidden() const
{
    return false;
}

void LayerSurface::surfaceGone()
{
    shut();
}

void LayerSurface::number(uint32_t window)
{
    m_number = window;
}

uint32_t LayerSurface::number() const
{
    return m_number;
}

uint32_t LayerSurface::window() const
{
    return m_window;
}

void LayerSurface::configure(uint32_t serial, float width, float height, uint32_t, float scale)
{
    if (m_surface) {
        m_surface->prefer(scale);
    }
    if (m_sent.size() >= mostUnanswered) {
        m_client.fail("too many configures without an answer");
        return;
    }
    m_sent.push_back(serial);
    zwlr_layer_surface_v1_send_configure(m_resource, serial, static_cast<uint32_t>(std::lround(width)), static_cast<uint32_t>(std::lround(height)));
}

void LayerSurface::close()
{
    zwlr_layer_surface_v1_send_closed(m_resource);
}

void LayerSurface::kill()
{
    m_client.kill();
}

void LayerSurface::screens(uint32_t home, uint32_t main, std::span<const std::byte> all)
{
    if (m_surface) {
        m_surface->setScreens(Whereabouts::of(home, main, all));
    }
}

void LayerSurface::placed(float, float)
{
}

void LayerSurface::bounds(float, float)
{
}
}
