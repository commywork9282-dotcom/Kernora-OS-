// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plain.h"

#include <xf86drm.h>
#include <xf86drmMode.h>

#include <sys/mman.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace kengine::drm
{
PlainPicture::PlainPicture(int fd, uint32_t handle, uint32_t width, uint32_t height, uint32_t pitch, size_t bytes)
    : m_fd(fd), m_handle(handle), m_width(width), m_height(height), m_pitch(pitch), m_bytes(bytes)
{
}

PlainPicture::~PlainPicture()
{
    if (m_memory) {
        munmap(m_memory, m_bytes);
    }
    if (m_frame) {
        drmModeRmFB(m_fd, m_frame);
    }
    drm_mode_destroy_dumb gone{m_handle};
    drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &gone);
}

std::unique_ptr<PlainPicture> PlainPicture::create(int fd, uint32_t width, uint32_t height, uint32_t format)
{
    drm_mode_create_dumb made{};
    made.width = width;
    made.height = height;
    made.bpp = 32;
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &made) != 0) {
        return {};
    }
    std::unique_ptr<PlainPicture> picture(new PlainPicture(fd, made.handle, width, height, made.pitch, made.size));
    drm_mode_map_dumb map{};
    map.handle = made.handle;
    if (made.pitch % 4 || made.pitch / 4 < width || made.size / made.pitch < height || drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0) {
        return {};
    }
    void *memory = mmap(nullptr, made.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(map.offset));
    if (memory == MAP_FAILED) {
        return {};
    }
    picture->m_memory = static_cast<std::byte *>(memory);
    picture->clear();
    if (format) {
        const std::array<uint32_t, 4> handles{made.handle}, pitches{made.pitch}, offsets{};
        if (drmModeAddFB2(fd, width, height, format, handles.data(), pitches.data(), offsets.data(), &picture->m_frame, 0) != 0) {
            picture->m_frame = 0;
            return {};
        }
    }
    return picture;
}

void PlainPicture::clear()
{
    std::memset(m_memory, 0, m_bytes);
}

void PlainPicture::fill(std::span<const uint32_t> pixels)
{
    for (uint32_t y = 0; y < m_height && pixels.size() >= size_t(m_width) * (y + 1); ++y) {
        std::memcpy(m_memory + size_t(m_pitch) * y, pixels.data() + size_t(m_width) * y, size_t(m_width) * 4);
    }
}

void PlainPicture::take(std::span<const uint32_t> colours, const Box &area)
{
    const auto width = static_cast<size_t>(area.right - area.left);
    for (int y = area.top; y < area.bottom; ++y) {
        auto *row = reinterpret_cast<uint32_t *>(m_memory + size_t(m_pitch) * static_cast<size_t>(y)) + area.left;
        swapRedAndBlue(colours.subspan(width * static_cast<size_t>(y - area.top), width), {row, width});
    }
}

void swapRedAndBlue(std::span<const uint32_t> from, std::span<uint32_t> to)
{
    std::ranges::transform(from, to.begin(), [](uint32_t pixel) {
        return (pixel & 0xff00ff00) | (pixel & 0xff) << 16 | (pixel >> 16 & 0xff);
    });
}
}
