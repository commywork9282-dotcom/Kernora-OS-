// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../server/dmabuf_image.h"

#include <GLES3/gl3.h>
#include <vector>

namespace kdengine
{
class Gpu;

class DmaBufGraphics final : public DmaBufImporter
{
public:
    explicit DmaBufGraphics(const Gpu &gpu);
    dev_t device() const override;
    std::span<const DmaFormat> formats() const override;
    std::unique_ptr<DmaTexture> import(const DmaBuffer &buffer) const override;
    static GLuint name(const DmaTexture *texture);

private:
    std::shared_ptr<const Gpu *> m_gpu;
    dev_t m_device = 0;
    bool m_modifiers = false;
    std::vector<DmaFormat> m_formats;
};
}
