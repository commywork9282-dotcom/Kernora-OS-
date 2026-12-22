// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "gpu.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <string_view>
#include <sys/stat.h>
#include <xf86drm.h>
#include <cstdlib>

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
    , m_nativeFence(has("EGL_ANDROID_native_fence_sync"))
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

std::unique_ptr<Gpu> Gpu::on(gbm_device *device, int drmFd)
{
    auto gpu = open(EGL_PLATFORM_GBM_KHR, device);
    if (gpu) {
        gpu->m_drmFd = drmFd;
    }
    return gpu;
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

bool Gpu::makeCurrent() const
{
    return (eglGetCurrentDisplay() == m_display && eglGetCurrentContext() == m_context) ||
        eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context);
}

dev_t Gpu::renderDevice() const
{
    const auto devicePath = [](const char *path) -> dev_t {
        struct stat info {};
        return path && stat(path, &info) == 0 && S_ISCHR(info.st_mode) ? info.st_rdev : 0;
    };
    const auto queryDisplay = reinterpret_cast<PFNEGLQUERYDISPLAYATTRIBEXTPROC>(eglGetProcAddress("eglQueryDisplayAttribEXT"));
    const auto queryDevice = reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(eglGetProcAddress("eglQueryDeviceStringEXT"));
    EGLAttrib device = 0;
    if (queryDisplay && queryDevice && queryDisplay(m_display, EGL_DEVICE_EXT, &device) && device) {
        const auto eglDevice = reinterpret_cast<EGLDeviceEXT>(device);
        if (lists(queryDevice(eglDevice, EGL_EXTENSIONS), "EGL_EXT_device_drm_render_node")) {
            if (const auto number = devicePath(queryDevice(eglDevice, EGL_DRM_RENDER_NODE_FILE_EXT))) {
                return number;
            }
        }
    }
    if (m_drmFd < 0) {
        return 0;
    }
    const std::unique_ptr<char, decltype(&std::free)> render(drmGetRenderDeviceNameFromFd(m_drmFd), std::free);
    if (const auto number = devicePath(render.get())) {
        return number;
    }
    struct stat info {};
    return fstat(m_drmFd, &info) == 0 && S_ISCHR(info.st_mode) ? info.st_rdev : 0;
}

kdp::UniqueFd Gpu::frameFence() const
{
    if (!m_nativeFence) {
        return {};
    }
    const auto create = reinterpret_cast<PFNEGLCREATESYNCKHRPROC>(eglGetProcAddress("eglCreateSyncKHR"));
    const auto destroy = reinterpret_cast<PFNEGLDESTROYSYNCKHRPROC>(eglGetProcAddress("eglDestroySyncKHR"));
    const auto duplicate = reinterpret_cast<PFNEGLDUPNATIVEFENCEFDANDROIDPROC>(eglGetProcAddress("eglDupNativeFenceFDANDROID"));
    if (!create || !destroy || !duplicate) {
        return {};
    }
    const EGLint attributes[] = {EGL_NONE};
    const auto sync = create(m_display, EGL_SYNC_NATIVE_FENCE_ANDROID, attributes);
    if (sync == EGL_NO_SYNC_KHR) {
        return {};
    }
    glFlush();
    kdp::UniqueFd fd(duplicate(m_display, sync));
    destroy(m_display, sync);
    return fd;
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
