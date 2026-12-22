// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "wire.h"

#include <EGL/egl.h>
#include <sys/types.h>

#include <memory>
#include <string>

struct gbm_device;

namespace kdengine
{
class Gpu
{
public:
    static std::unique_ptr<Gpu> headless();
    static std::unique_ptr<Gpu> on(gbm_device *device, int drmFd);
    ~Gpu();
    Gpu(const Gpu &) = delete;
    Gpu &operator=(const Gpu &) = delete;

    EGLDisplay display() const
    {
        return m_display;
    }
    bool makeCurrent() const;
    dev_t renderDevice() const;
    bool hasNativeFence() const { return m_nativeFence; }
    kdp::UniqueFd frameFence() const;
    bool has(const char *extension) const;
    std::string name() const;

private:
    Gpu(EGLDisplay display, EGLContext context);
    static std::unique_ptr<Gpu> open(EGLenum platform, void *native);

    EGLDisplay m_display;
    EGLContext m_context;
    int m_drmFd = -1;
    bool m_nativeFence = false;
};
}
