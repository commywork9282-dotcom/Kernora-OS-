// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "contrast.h"

#include "resource.h"

#include <contrast-server.h>
#include <utility>

namespace bridge
{
namespace
{
void setNumber(wl_client *, wl_resource *, wl_fixed_t)
{
}

const struct org_kde_kwin_contrast_interface contrastCalls{
    .commit = [](wl_client *, wl_resource *) {},
    .set_region = [](wl_client *, wl_resource *, wl_resource *) {},
    .set_contrast = setNumber,
    .set_intensity = setNumber,
    .set_saturation = setNumber,
    .release = letGo,
    .set_frost = [](wl_client *, wl_resource *, int32_t, int32_t, int32_t, int32_t) {},
    .unset_frost = [](wl_client *, wl_resource *) {},
};

const struct org_kde_kwin_contrast_manager_interface managerCalls{
    .create = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *) {
        makePlain(client, org_kde_kwin_contrast_interface, &contrastCalls, wl_resource_get_version(manager), id);
    },
    .unset = [](wl_client *, wl_resource *, wl_resource *) {},
};
}

void ContrastManager::offer(wl_display *display, bool on)
{
    if (!on && m_global) {
        m_retired.add(std::exchange(m_global, nullptr));
    }
    if (!on || m_global) {
        return;
    }
    m_global = wl_global_create(display, &org_kde_kwin_contrast_manager_interface, 2, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, org_kde_kwin_contrast_manager_interface, &managerCalls, static_cast<int>(version), id);
    });
}

void ContrastManager::clear()
{
    m_retired.clear();
}
}
