// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "card.h"

#include <memory>
#include <sys/types.h>
#include <xf86drm.h>

namespace bridge
{
std::string nodeOf(uint64_t number)
{
    drmDevice *found = nullptr;
    if (drmGetDeviceFromDevId(static_cast<dev_t>(number), 0, &found) != 0) {
        return {};
    }
    const std::unique_ptr<drmDevice, void (*)(drmDevice *)> device(found, [](drmDevice *old) { drmFreeDevice(&old); });
    for (const int kind : {DRM_NODE_RENDER, DRM_NODE_PRIMARY}) {
        if (device->available_nodes & 1 << kind) {
            return device->nodes[kind];
        }
    }
    return {};
}
}
