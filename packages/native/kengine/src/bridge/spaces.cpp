// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "spaces.h"

#include "org-kde-plasma-virtual-desktop-server.h"
#include "resource.h"
#include "text.h"

#include <algorithm>

namespace bridge
{
namespace
{
using kdp::DesktopAction;

const struct org_kde_plasma_virtual_desktop_management_interface managerCalls = {
    .get_virtual_desktop = [](wl_client *, wl_resource *manager, uint32_t id, const char *name) {
        from<Spaces>(manager)->give(manager, id, name);
    },
    .request_create_virtual_desktop = [](wl_client *, wl_resource *manager, const char *name, uint32_t position) {
        from<Spaces>(manager)->request(DesktopAction::create, 0, {}, std::min(position, 20u), name);
    },
    .request_remove_virtual_desktop = [](wl_client *, wl_resource *manager, const char *desktop) {
        from<Spaces>(manager)->request(DesktopAction::remove, 0, desktop);
    },
};

void sendRows(wl_resource *manager, uint32_t rows)
{
    if (wl_resource_get_version(manager) >= ORG_KDE_PLASMA_VIRTUAL_DESKTOP_MANAGEMENT_ROWS_SINCE_VERSION) {
        org_kde_plasma_virtual_desktop_management_send_rows(manager, rows);
    }
}

void sendActive(wl_resource *resource, bool active)
{
    if (active) {
        org_kde_plasma_virtual_desktop_send_activated(resource);
    } else {
        org_kde_plasma_virtual_desktop_send_deactivated(resource);
    }
}
}

Spaces::Spaces(wl_display *display)
{
    wl_global_create(display, &org_kde_plasma_virtual_desktop_management_interface, 2, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        auto *spaces = static_cast<Spaces *>(data);
        if (std::ranges::count_if(spaces->m_managers, [&](wl_resource *resource) { return wl_resource_get_client(resource) == client; }) >= 16) {
            wl_client_post_implementation_error(client, "too many desktop managers");
            return;
        }
        if (wl_resource *manager = makePlain(client, org_kde_plasma_virtual_desktop_management_interface, &managerCalls, static_cast<int>(version), id,
                                             data, [](wl_resource *resource) {
            std::erase(from<Spaces>(resource)->m_managers, resource);
        })) {
            spaces->describe(manager);
        }
    });
}

std::string_view Spaces::idAt(uint32_t position) const
{
    return position < m_desktops.size() ? std::string_view(m_desktops[position].id) : std::string_view();
}

int32_t Spaces::positionOf(std::string_view id) const
{
    const auto at = std::ranges::find(m_desktops, id, &Desktop::id);
    return at == m_desktops.end() ? -1 : static_cast<int32_t>(at - m_desktops.begin());
}

void Spaces::attach(kdp::Display &engine, uint32_t desk)
{
    m_engine = &engine;
    m_desk = desk;
}

void Spaces::request(DesktopAction action, uint32_t window, std::string_view id, uint32_t position, std::string_view name)
{
    if (!m_engine || name.size() > 512 || !readable(name) || (!id.empty() && positionOf(id) < 0)) {
        return;
    }
    kdp::desk::desktop_action(m_engine->channel(), m_desk, static_cast<uint32_t>(action), window, id, position, name);
}

void Spaces::describe(wl_resource *manager)
{
    m_managers.push_back(manager);
    for (uint32_t position = 0; position < m_desktops.size(); ++position) {
        org_kde_plasma_virtual_desktop_management_send_desktop_created(manager, m_desktops[position].id.c_str(), position);
    }
    sendRows(manager, m_rows);
    org_kde_plasma_virtual_desktop_management_send_done(manager);
}

void Spaces::give(wl_resource *manager, uint32_t object, std::string_view id)
{
    wl_client *client = wl_resource_get_client(manager);
    if (std::ranges::count_if(m_objects, [&](const auto &at) { return wl_resource_get_client(at.first) == client; }) >= 80) {
        wl_client_post_implementation_error(client, "too many virtual desktop objects");
        return;
    }
    static const struct org_kde_plasma_virtual_desktop_interface calls = {
        .request_activate = [](wl_client *, wl_resource *resource) {
            auto *spaces = from<Spaces>(resource);
            if (const auto at = spaces->m_objects.find(resource); at != spaces->m_objects.end() && !at->second.empty()) {
                spaces->request(DesktopAction::activate, 0, at->second);
            }
        },
    };
    wl_resource *resource = makePlain(client, org_kde_plasma_virtual_desktop_interface, &calls, 1, object, this, [](wl_resource *removed) {
        from<Spaces>(removed)->m_objects.erase(removed);
    });
    if (!resource) {
        return;
    }
    const auto position = positionOf(id);
    if (position < 0) {
        m_objects.emplace(resource, std::string());
        org_kde_plasma_virtual_desktop_send_removed(resource);
        return;
    }
    const auto &desktop = m_desktops[static_cast<size_t>(position)];
    m_objects.emplace(resource, desktop.id);
    org_kde_plasma_virtual_desktop_send_desktop_id(resource, desktop.id.c_str());
    org_kde_plasma_virtual_desktop_send_name(resource, desktop.name.c_str());
    if (desktop.id == m_current) {
        sendActive(resource, true);
    }
    org_kde_plasma_virtual_desktop_send_done(resource);
}

void Spaces::stage(std::string_view id, std::string_view name)
{
    m_staged.push_back({std::string(id), std::string(name)});
}

void Spaces::commit(uint32_t rows, std::string_view current)
{
    auto before = std::exchange(m_desktops, std::exchange(m_staged, {}));
    for (wl_resource *manager : m_managers) {
        for (const auto &desktop : before) {
            if (positionOf(desktop.id) < 0) {
                org_kde_plasma_virtual_desktop_management_send_desktop_removed(manager, desktop.id.c_str());
            }
        }
        for (uint32_t position = 0; position < m_desktops.size(); ++position) {
            const auto &desktop = m_desktops[position];
            if (std::ranges::find(before, desktop.id, &Desktop::id) == before.end()) {
                org_kde_plasma_virtual_desktop_management_send_desktop_created(manager, desktop.id.c_str(), position);
            }
        }
        if (rows != m_rows) {
            sendRows(manager, rows);
        }
        org_kde_plasma_virtual_desktop_management_send_done(manager);
    }
    for (auto &[resource, id] : m_objects) {
        if (id.empty()) {
            continue;
        }
        const auto at = positionOf(id);
        if (at < 0) {
            id.clear();
            org_kde_plasma_virtual_desktop_send_removed(resource);
        } else {
            const auto previous = std::ranges::find(before, id, &Desktop::id);
            const auto &desktop = m_desktops[static_cast<size_t>(at)];
            if (previous != before.end() && previous->name != desktop.name) {
                org_kde_plasma_virtual_desktop_send_name(resource, desktop.name.c_str());
                org_kde_plasma_virtual_desktop_send_done(resource);
            }
        }
    }
    m_rows = rows;
    activate(current);
}

void Spaces::activate(std::string_view current)
{
    if (m_current == current) {
        return;
    }
    const auto old = std::exchange(m_current, std::string(current));
    for (const auto &[resource, id] : m_objects) {
        if (!id.empty() && (id == old || id == m_current)) {
            sendActive(resource, id == m_current);
            org_kde_plasma_virtual_desktop_send_done(resource);
        }
    }
}
}
