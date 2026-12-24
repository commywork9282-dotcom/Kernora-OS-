// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "old_drm.h"

#include "card.h"
#include "resource.h"
#include "wayland-drm-server.h"

#include <string>
#include <unistd.h>

namespace bridge
{
namespace
{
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
