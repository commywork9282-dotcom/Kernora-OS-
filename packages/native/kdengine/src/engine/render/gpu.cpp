// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "gpu.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <string_view>

namespace kdengine
{
namespace
{
bool lists(const char *all, std::string_view wanted)
{
    std::string_view rest = all ? all : "";
    while (!rest.empty()) {
        const size_t end = std::min(rest.find(' '), rest.size());
        if (rest.substr(0, end) == wanted) {
            return true;
        }
        rest.remove_prefix(std::min(end + 1, rest.size()));
    }
    return false;
}
}

Gpu::Gpu(EGLDisplay display, EGLContext context)
    : m_display(display)
    , m_context(context)
{
}

Gpu::~Gpu()
{
    eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(m_display, m_context);
    eglTerminate(m_display);
    eglReleaseThread();
}

std::unique_ptr<Gpu> Gpu::headless()
{
    return open(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY);
}

std::unique_ptr<Gpu> Gpu::on(gbm_device *device)
{
    return open(EGL_PLATFORM_GBM_KHR, device);
}

std::unique_ptr<Gpu> Gpu::open(EGLenum platform, void *native)
{
    const EGLDisplay display = eglGetPlatformDisplay(platform, native, nullptr);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
        return nullptr;
    }
    const char *extensions = eglQueryString(display, EGL_EXTENSIONS);
    if (!lists(extensions, "EGL_KHR_no_config_context") || !lists(extensions, "EGL_KHR_surfaceless_context") || !eglBindAPI(EGL_OPENGL_ES_API)) {
        eglTerminate(display);
        return nullptr;
    }
    const EGLint plain[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
    const EGLint urgent[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_CONTEXT_PRIORITY_LEVEL_IMG, EGL_CONTEXT_PRIORITY_HIGH_IMG, EGL_NONE};
    const bool priority = lists(extensions, "EGL_IMG_context_priority");
    EGLContext context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, priority ? urgent : plain);
    if (context == EGL_NO_CONTEXT && priority) {
        context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, plain);
    }
    if (context == EGL_NO_CONTEXT || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
        if (context != EGL_NO_CONTEXT) {
            eglDestroyContext(display, context);
        }
        eglTerminate(display);
        return nullptr;
    }
    return std::unique_ptr<Gpu>(new Gpu(display, context));
}

bool Gpu::has(const char *extension) const
{
    return lists(eglQueryString(m_display, EGL_EXTENSIONS), extension);
}

std::string Gpu::name() const
{
    const GLubyte *text = glGetString(GL_RENDERER);
    return text ? reinterpret_cast<const char *>(text) : "";
}
}
