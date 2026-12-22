// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"

#include <optional>
#include <span>

struct gbm_device;

namespace kengine::drm
{
std::optional<DmaBuffer> allocate(gbm_device *device, uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers);
}
