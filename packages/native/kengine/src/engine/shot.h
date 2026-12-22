// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motion.h"
#include "scene.h"
#include "wire.h"

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace kengine
{
class SharedCanvas
{
public:
    static std::shared_ptr<SharedCanvas> map(const kdp::UniqueFd &memory, uint32_t width, uint32_t height, uint32_t stride);
    ~SharedCanvas();
    SharedCanvas(const SharedCanvas &) = delete;
    SharedCanvas &operator=(const SharedCanvas &) = delete;

    int width() const;
    int height() const;
    void fill(std::span<const uint8_t> rgba);

private:
    SharedCanvas(void *memory, uint32_t width, uint32_t height, uint32_t stride);

    std::byte *m_memory;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_stride;
};

struct Shot {
    std::shared_ptr<SharedCanvas> canvas;
    std::vector<LayerId> layers;
    View view;
    std::function<void(bool good, Nanoseconds time)> done;
    bool screen = false;
};
}
