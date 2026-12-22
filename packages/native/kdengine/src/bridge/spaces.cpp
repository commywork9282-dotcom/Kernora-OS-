// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "spaces.h"

#include "org-kde-plasma-virtual-desktop-server.h"
#include "resource.h"

namespace bridge
{
namespace
{
const struct org_kde_plasma_virtual_desktop_interface spaceCalls = {
    .request_activate = ignore<>,
};

void giveSpace(wl_client *client, wl_resource *manager, uint32_t id, const char *name)
{
    const auto *spaces = from<Spaces>(manager);
    wl_resource *space = makePlain(client, org_kde_plasma_virtual_desktop_interface, &spaceCalls, 1, id);
    if (!space) {
        return;
    }
    if (spaces->current() != name) {
        org_kde_plasma_virtual_desktop_send_removed(space);
        return;
    }
    org_kde_plasma_virtual_desktop_send_desktop_id(space, name);
    org_kde_plasma_virtual_desktop_send_name(space, "Desktop 1");
    org_kde_plasma_virtual_desktop_send_activated(space);
    org_kde_plasma_virtual_desktop_send_done(space);
}

const struct org_kde_plasma_virtual_desktop_management_interface managerCalls = {
    .get_virtual_desktop = giveSpace,
    .request_create_virtual_desktop = ignore<const char *, uint32_t>,
    .request_remove_virtual_desktop = ignore<const char *>,
};
}

Spaces::Spaces(wl_display *display)
    : m_current("6b647000-0000-4000-8000-000000000001")
{
    wl_global_create(display, &org_kde_plasma_virtual_desktop_management_interface, 2, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        if (wl_resource *manager = makePlain(client, org_kde_plasma_virtual_desktop_management_interface, &managerCalls, static_cast<int>(version), id, data)) {
            static_cast<const Spaces *>(data)->describe(manager);
        }
    });
}

const std::string &Spaces::current() const
{
    return m_current;
}

void Spaces::describe(wl_resource *manager) const
{
    org_kde_plasma_virtual_desktop_management_send_desktop_created(manager, m_current.c_str(), 0);
    if (wl_resource_get_version(manager) >= ORG_KDE_PLASMA_VIRTUAL_DESKTOP_MANAGEMENT_ROWS_SINCE_VERSION) {
        org_kde_plasma_virtual_desktop_management_send_rows(manager, 1);
    }
    org_kde_plasma_virtual_desktop_management_send_done(manager);
}
}
