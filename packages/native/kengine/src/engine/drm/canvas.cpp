// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canvas.h"

#include <drm_fourcc.h>
#include <gbm.h>

#include <memory>

namespace kengine::drm
{
std::optional<DmaBuffer> allocate(gbm_device *device, uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers)
{
    using Memory = std::unique_ptr<gbm_bo, decltype(&gbm_bo_destroy)>;
    Memory memory(nullptr, gbm_bo_destroy);
    if (!modifiers.empty()) {
        memory.reset(gbm_bo_create_with_modifiers2(device, width, height, format, modifiers.data(), static_cast<unsigned>(modifiers.size()), GBM_BO_USE_RENDERING));
    }
    if (!memory) {
        memory.reset(gbm_bo_create(device, width, height, format, GBM_BO_USE_RENDERING));
    }
    if (!memory) {
        return std::nullopt;
    }
    const int count = gbm_bo_get_plane_count(memory.get());
    DmaBuffer buffer{width, height, format, gbm_bo_get_modifier(memory.get()), static_cast<uint32_t>(count), {}};
    if (count < 1 || static_cast<size_t>(count) > buffer.planes.size()) {
        return std::nullopt;
    }
    for (int i = 0; i < count; ++i) {
        DmaPlane &plane = buffer.planes[static_cast<size_t>(i)];
        plane.fd = kdp::UniqueFd(gbm_bo_get_fd_for_plane(memory.get(), i));
        plane.offset = gbm_bo_get_offset(memory.get(), i);
        plane.stride = gbm_bo_get_stride_for_plane(memory.get(), i);
        if (!plane.fd || !plane.stride) {
            return std::nullopt;
        }
    }
    return buffer;
}
}
