// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dmabuf.h"
#include "gpu.h"

#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>
#include <drm_fourcc.h>

#include <algorithm>
#include <bit>
#include <string_view>

namespace kengine
{
namespace
{
constexpr EGLint mostQueryEntries = 4096;
constexpr std::array<EGLint, 8> rgbFormats{
    DRM_FORMAT_XRGB8888, DRM_FORMAT_ARGB8888, DRM_FORMAT_XBGR8888, DRM_FORMAT_ABGR8888,
    DRM_FORMAT_XRGB2101010, DRM_FORMAT_ARGB2101010, DRM_FORMAT_XBGR2101010, DRM_FORMAT_ABGR2101010,
};

constexpr EGLint planeAttributes[][5] = {
    {EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE3_FD_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT},
};

bool imageTextures()
{
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto *extension = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
        if (extension && std::string_view(extension) == "GL_OES_EGL_image") {
            return true;
        }
    }
    return false;
}

class ImageTexture final : public DmaTexture
{
public:
    ImageTexture(const std::shared_ptr<const Gpu *> &gpu, GLuint texture)
        : name(texture)
        , m_gpu(gpu)
    {
    }
    ~ImageTexture() override
    {
        if (const auto gpu = m_gpu.lock(); gpu && (*gpu)->makeCurrent()) {
            glDeleteTextures(1, &name);
        }
    }

    const GLuint name;

private:
    std::weak_ptr<const Gpu *> m_gpu;
};
}

std::vector<uint64_t> modifiersToOffer(std::vector<uint64_t> known, const std::vector<bool> &externalOnly)
{
    if (known.empty()) {
        return {DRM_FORMAT_MOD_INVALID, DRM_FORMAT_MOD_LINEAR};
    }
    std::vector<uint64_t> usable;
    for (size_t i = 0; i < known.size(); ++i) {
        if (!externalOnly[i] && known[i] != DRM_FORMAT_MOD_INVALID) {
            usable.push_back(known[i]);
        }
    }
    if (!usable.empty()) {
        usable.push_back(DRM_FORMAT_MOD_INVALID);
    }
    return usable;
}

std::vector<uint64_t> modifiersToAllocate(std::span<const DmaFormat> offered, uint32_t format)
{
    std::vector<uint64_t> named;
    for (const DmaFormat &entry : offered) {
        if (entry.format == format && entry.modifier != DRM_FORMAT_MOD_INVALID) {
            named.push_back(entry.modifier);
        }
    }
    if (named == std::vector<uint64_t>{DRM_FORMAT_MOD_LINEAR}) {
        named.clear();
    }
    return named;
}

DmaBufGraphics::DmaBufGraphics(const Gpu &gpu)
    : m_gpu(std::make_shared<const Gpu *>(&gpu))
{
    m_modifiers = gpu.has("EGL_EXT_image_dma_buf_import") && gpu.has("EGL_EXT_image_dma_buf_import_modifiers") && imageTextures();
    if (!m_modifiers) {
        return;
    }
    const auto queryFormats = reinterpret_cast<PFNEGLQUERYDMABUFFORMATSEXTPROC>(eglGetProcAddress("eglQueryDmaBufFormatsEXT"));
    const auto queryModifiers = reinterpret_cast<PFNEGLQUERYDMABUFMODIFIERSEXTPROC>(eglGetProcAddress("eglQueryDmaBufModifiersEXT"));
    EGLint count = 0;
    if (!queryFormats || !queryModifiers || !queryFormats(gpu.display(), 0, nullptr, &count) || count <= 0 || count > mostQueryEntries) {
        return;
    }
    std::vector<EGLint> formats(count);
    if (!queryFormats(gpu.display(), count, formats.data(), &count) || count < 0 || static_cast<size_t>(count) > formats.size()) {
        return;
    }
    formats.resize(count);
    for (const EGLint format : rgbFormats) {
        if (std::ranges::find(formats, format) == formats.end()) {
            continue;
        }
        if (!queryModifiers(gpu.display(), format, 0, nullptr, nullptr, &count) || count < 0 || count > mostQueryEntries) {
            count = 0;
        }
        std::vector<EGLuint64KHR> modifiers(count);
        std::vector<EGLBoolean> external(count);
        if (count && (!queryModifiers(gpu.display(), format, count, modifiers.data(), external.data(), &count) ||
            count < 0 || static_cast<size_t>(count) > modifiers.size())) {
            count = 0;
        }
        modifiers.resize(count);
        for (const uint64_t modifier : modifiersToOffer({modifiers.begin(), modifiers.end()}, {external.begin(), external.end()})) {
            m_formats.push_back({static_cast<uint32_t>(format), 0, modifier});
        }
    }
    if (!m_formats.empty()) {
        m_device = gpu.renderDevice();
    }
}

dev_t DmaBufGraphics::device() const
{
    return m_device;
}

std::span<const DmaFormat> DmaBufGraphics::formats() const
{
    return m_formats;
}

std::unique_ptr<DmaTexture> DmaBufGraphics::import(const DmaBuffer &buffer) const
{
    const Gpu &gpu = **m_gpu;
    const auto target = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    if (!m_modifiers || !target || !buffer.count || buffer.count > buffer.planes.size() || !gpu.makeCurrent()) {
        return {};
    }
    std::vector<EGLAttrib> attributes{EGL_WIDTH, buffer.width, EGL_HEIGHT, buffer.height, EGL_LINUX_DRM_FOURCC_EXT, buffer.format};
    for (uint32_t i = 0; i < buffer.count; ++i) {
        const auto &plane = buffer.planes[i];
        const auto &keys = planeAttributes[i];
        attributes.insert(attributes.end(), {keys[0], plane.fd.get(), keys[1], plane.offset, keys[2], plane.stride});
        if (buffer.modifier != DRM_FORMAT_MOD_INVALID) {
            const auto low = std::bit_cast<EGLint>(static_cast<uint32_t>(buffer.modifier));
            const auto high = std::bit_cast<EGLint>(static_cast<uint32_t>(buffer.modifier >> 32));
            attributes.insert(attributes.end(), {keys[3], low, keys[4], high});
        }
    }
    attributes.push_back(EGL_NONE);
    const EGLImage image = eglCreateImage(gpu.display(), EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attributes.data());
    if (image == EGL_NO_IMAGE) {
        return {};
    }
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    target(GL_TEXTURE_2D, image);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (buffer.format == DRM_FORMAT_XRGB8888 || buffer.format == DRM_FORMAT_XBGR8888 ||
        buffer.format == DRM_FORMAT_XRGB2101010 || buffer.format == DRM_FORMAT_XBGR2101010) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    }
    const bool ok = texture && glGetError() == GL_NO_ERROR;
    glBindTexture(GL_TEXTURE_2D, 0);
    eglDestroyImage(gpu.display(), image);
    if (!ok) {
        glDeleteTextures(1, &texture);
        return {};
    }
    return std::make_unique<ImageTexture>(m_gpu, texture);
}

GLuint DmaBufGraphics::name(const DmaTexture *texture)
{
    const auto *image = dynamic_cast<const ImageTexture *>(texture);
    return image ? image->name : 0;
}
}
