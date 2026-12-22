// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"
#include "wire.h"

#include <memory>

namespace kdengine
{
class SharedImage
{
public:
    struct Shape {
        uint32_t offset = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t stride = 0;
        uint32_t format = 0;
    };

    static std::shared_ptr<SharedImage> map(kdp::UniqueFd memory, const Shape &shape);
    ~SharedImage();
    SharedImage(const SharedImage &) = delete;
    SharedImage &operator=(const SharedImage &) = delete;

    const Shape &shape() const;
    const Pixels &pixels() const;
    size_t bytes() const;

private:
    SharedImage(void *memory, size_t bytes, size_t skipped, const Shape &shape);

    void *m_memory;
    size_t m_bytes;
    Shape m_shape;
    Pixels m_pixels;
};
}
