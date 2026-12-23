// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "launches.h"

#include "resource.h"

#include <algorithm>
#include <plasma-window-management-server.h>
#include <utility>

namespace bridge
{
void Launches::announce(wl_display *display)
{
    wl_global_create(display, &org_kde_plasma_activation_feedback_interface, 1, this, [](wl_client *client, void *data, uint32_t, uint32_t id) {
        static const struct org_kde_plasma_activation_feedback_interface calls{letGo};
        auto &launches = *static_cast<Launches *>(data);
        if (wl_resource *watcher = makePlain(client, org_kde_plasma_activation_feedback_interface, &calls, 1, id, &launches, [](wl_resource *gone) {
                std::erase(from<Launches>(gone)->m_watchers, gone);
            })) {
            launches.m_watchers.push_back(watcher);
        }
    });
}

void Launches::show(const std::string &app)
{
    finish();
    static const struct org_kde_plasma_activation_interface calls{letGo};
    for (wl_resource *watcher : m_watchers) {
        wl_resource *launch = makePlain(wl_resource_get_client(watcher), org_kde_plasma_activation_interface, &calls, 1, 0, this, [](wl_resource *gone) {
            std::erase(from<Launches>(gone)->m_current, gone);
        });
        if (launch) {
            m_current.push_back(launch);
            org_kde_plasma_activation_feedback_send_activation(watcher, launch);
            org_kde_plasma_activation_send_app_id(launch, app.c_str());
        }
    }
}

void Launches::finish()
{
    for (wl_resource *launch : std::exchange(m_current, {})) {
        org_kde_plasma_activation_send_finished(launch);
    }
}
}
