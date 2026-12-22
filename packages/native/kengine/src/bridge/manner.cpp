// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "manner.h"

#include "kind.h"

#include "plasma-shell-server.h"

#include <algorithm>
#include <array>

namespace bridge
{
namespace
{
constexpr uint32_t neverKeys = 0;
constexpr uint32_t alwaysKeys = 2;
constexpr int32_t farthest = 1 << 19;

struct Rank {
    uint32_t level;
    bool plain;
    WindowKind kind;
};

constexpr std::array<Rank, 8> rankOfRole = {{
    {2, true, NormalKind},
    {0, true, DesktopKind},
    {3, false, DockKind},
    {8, false, OnScreenDisplayKind},
    {4, false, NotificationKind},
    {6, false, TooltipKind},
    {7, false, CriticalNotificationKind},
    {3, true, AppletPopupKind},
}};

const struct org_kde_plasma_surface_interface surfaceCalls = {
    .destroy = letGo,
    .set_output = on<&Manner::set_output>,
    .set_position = on<&Manner::set_position>,
    .set_role = on<&Manner::set_role>,
    .set_panel_behavior = on<&Manner::set_panel_behavior>,
    .set_skip_taskbar = on<&Manner::set_skip_taskbar>,
    .panel_auto_hide_hide = on<&Manner::refuse>,
    .panel_auto_hide_show = on<&Manner::refuse>,
    .set_panel_takes_focus = on<&Manner::set_panel_takes_focus>,
    .set_skip_switcher = on<&Manner::set_skip_switcher>,
    .open_under_cursor = on<&Manner::open_under_cursor>,
};

const struct org_kde_plasma_shell_interface shellCalls = {
    .get_surface =
        [](wl_client *client, wl_resource *shell, uint32_t id, wl_resource *target) {
            auto *surface = from<Surface>(target);
            if (Manner *manner = make<Manner>(client, org_kde_plasma_surface_interface, &surfaceCalls, wl_resource_get_version(shell), id, *surface)) {
                surface->manner = manner->link();
            }
        },
};
}

void Manner::announce(wl_display *display)
{
    wl_global_create(display, &org_kde_plasma_shell_interface, 8, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, org_kde_plasma_shell_interface, &shellCalls, static_cast<int>(version), id);
    });
}

Manner::Manner(wl_resource *resource, Surface &surface)
    : Linked(this)
    , m_resource(resource)
    , m_client(surface.client())
    , m_surface(surface.link())
{
}

void Manner::set_output(wl_resource *)
{
}

void Manner::set_position(int32_t x, int32_t y)
{
    m_at = {std::clamp(x, -farthest, farthest), std::clamp(y, -farthest, farthest)};
    changed();
}

void Manner::set_role(uint32_t role)
{
    if (role < rankOfRole.size()) {
        m_role = role;
        changed();
    }
}

void Manner::set_panel_behavior(uint32_t)
{
}

void Manner::set_skip_taskbar(uint32_t skip)
{
    m_noTask = skip != 0;
    changed();
}

void Manner::set_panel_takes_focus(uint32_t takes)
{
    m_takesKeys = takes != 0;
    changed();
}

void Manner::set_skip_switcher(uint32_t skip)
{
    m_noSwitch = skip != 0;
    changed();
}

void Manner::open_under_cursor()
{
    m_underPointer = true;
    changed();
}

void Manner::refuse()
{
    wl_resource_post_error(m_resource, ORG_KDE_PLASMA_SURFACE_ERROR_PANEL_NOT_AUTO_HIDE, "panels hide themselves through layer shell");
}

uint32_t Manner::keys() const
{
    return rankOfRole[m_role].plain || m_takesKeys ? alwaysKeys : neverKeys;
}

uint32_t Manner::hints() const
{
    return (m_noTask ? 1u : 0u) | (m_noSwitch ? 2u : 0u) | (m_underPointer ? 4u : 0u) | (m_role ? 16u : 0u);
}

uint32_t Manner::windowKind() const
{
    return rankOfRole[m_role].kind;
}

void Manner::tell(uint32_t window) const
{
    kdp::Channel &channel = m_client.channel();
    kdp::window::set_level(channel, window, rankOfRole[m_role].level);
    kdp::window::set_keys(channel, window, keys());
    kdp::window::set_hints(channel, window, hints());
    if (m_at) {
        kdp::window::set_place(channel, window, static_cast<float>(m_at->first), static_cast<float>(m_at->second));
    }
}

void Manner::changed() const
{
    const Surface *surface = m_surface.get();
    if (!surface || !surface->role() || !surface->role()->window()) {
        return;
    }
    if (surface->kind() == RoleKind::Toplevel) {
        tell(surface->role()->window());
    }
    surface->role()->mannerChanged();
}
}
