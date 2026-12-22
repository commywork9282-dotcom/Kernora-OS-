// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "output_order.h"

#include "resource.h"
#include "screens.h"

#include <algorithm>
#include <kde-output-order-v1-server.h>

namespace bridge
{
OutputOrder::OutputOrder(const Screens &screens)
    : m_screens(screens)
{
}

void OutputOrder::announce(wl_display *display)
{
    wl_global_create(display, &kde_output_order_v1_interface, 1, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        static const struct kde_output_order_v1_interface calls{letGo};
        auto &order = *static_cast<OutputOrder *>(data);
        if (auto *resource = makePlain(client, kde_output_order_v1_interface, &calls, static_cast<int>(version), id, &order, [](wl_resource *gone) {
                std::erase(from<OutputOrder>(gone)->m_resources, gone);
            })) {
            order.m_resources.push_back(resource);
            order.send(resource);
        }
    });
}

void OutputOrder::send(wl_resource *resource) const
{
    for (const auto &output : m_screens.outputs()) {
        kde_output_order_v1_send_output(resource, output->title().c_str());
    }
    kde_output_order_v1_send_done(resource);
}

void OutputOrder::changed() const
{
    for (auto *resource : m_resources) {
        send(resource);
    }
}
}
