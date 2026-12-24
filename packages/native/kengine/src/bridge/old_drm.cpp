// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "old_drm.h"

#include "resource.h"
#include "wayland-drm-server.h"

#include <memory>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <xf86drm.h>

namespace bridge
{
namespace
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

void refuse(wl_resource *resource)
{
    wl_resource_post_error(resource, WL_DRM_ERROR_INVALID_NAME, "wl_drm makes no buffers here, linux-dmabuf does");
}

const struct wl_drm_interface calls{
    .authenticate = [](wl_client *, wl_resource *resource, uint32_t) { wl_drm_send_authenticated(resource); },
    .create_buffer = [](wl_client *, wl_resource *resource, uint32_t, uint32_t, int32_t, int32_t, uint32_t, uint32_t) { refuse(resource); },
    .create_planar_buffer = [](wl_client *, wl_resource *resource, uint32_t, uint32_t, int32_t, int32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t,
                               int32_t) { refuse(resource); },
    .create_prime_buffer =
        [](wl_client *, wl_resource *resource, uint32_t, int32_t file, int32_t, int32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {
            close(file);
            refuse(resource);
        },
};
}

void announceOldDrm(wl_display *display, uint64_t device)
{
    static std::string node;
    node = nodeOf(device);
    if (node.empty()) {
        return;
    }
    wl_global_create(display, &wl_drm_interface, 2, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        if (wl_resource *resource = makePlain(client, wl_drm_interface, &calls, static_cast<int>(version), id)) {
            wl_drm_send_device(resource, node.c_str());
            if (version >= WL_DRM_CREATE_PRIME_BUFFER_SINCE_VERSION) {
                wl_drm_send_capabilities(resource, WL_DRM_CAPABILITY_PRIME);
            }
        }
    });
}
}
