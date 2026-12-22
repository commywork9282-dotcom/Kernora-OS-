// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dmabuf_image.h"

#include <algorithm>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <limits>
#include <string>
#include <linux/magic.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/vfs.h>
#include <unistd.h>
#include <utility>

namespace kdengine
{
DmaBufFeedback::DmaBufFeedback(const DmaBufImporter &from)
    : importer(from)
{
    const auto entries = std::as_bytes(from.formats());
    if (!from.device() || entries.empty()) {
        return;
    }
    kdp::UniqueFd fd(memfd_create("kdp-dmabuf", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (fd && write(fd.get(), entries.data(), entries.size()) == static_cast<ssize_t>(entries.size()) &&
        fcntl(fd.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL) == 0) {
        table = std::move(fd);
    }
}

kdp::UniqueFd DmaBufFeedback::openTable() const
{
    const std::string path = "/proc/self/fd/" + std::to_string(table.get());
    return kdp::UniqueFd(open(path.c_str(), O_RDONLY | O_CLOEXEC));
}

DmaBufImage::DmaBufImage(DmaBuffer buffer)
    : m_buffer(std::move(buffer))
{
}

DmaBufImage::Result DmaBufImage::add(const DmaBufImporter &importer, DmaPlane plane)
{
    constexpr auto limit = std::numeric_limits<int32_t>::max();
    const bool linear = m_buffer.modifier == DRM_FORMAT_MOD_LINEAR;
    if (plane.offset > limit || plane.stride == 0 || plane.stride > limit ||
        (linear && (plane.offset % 4 || plane.stride % 4 || plane.stride < m_buffer.width * 4))) {
        return Result::BadValue;
    }
    struct statfs filesystem {};
    if (fstatfs(plane.fd.get(), &filesystem) != 0 || filesystem.f_type != DMA_BUF_MAGIC) {
        m_failed = true;
    } else {
        const off_t size = lseek(plane.fd.get(), 0, SEEK_END);
        lseek(plane.fd.get(), 0, SEEK_SET);
        const uint64_t end = linear ? uint64_t{plane.offset} + uint64_t{plane.stride} * (m_buffer.height - 1) + m_buffer.width * 4
                                    : uint64_t{plane.offset} + 1;
        if (size < 0 || end > static_cast<uint64_t>(size)) {
            return Result::BadValue;
        }
        m_buffer.planes[m_received] = std::move(plane);
    }
    if (++m_received < m_buffer.count) {
        return Result::More;
    }
    if (!m_failed) {
        m_texture = importer.import(m_buffer);
    }
    if (!m_texture) {
        m_buffer.planes = {};
        return Result::Failed;
    }
    return Result::Ready;
}

bool DmaBufImage::complete() const
{
    return m_received == m_buffer.count;
}

bool DmaBufImage::readyToRead() const
{
    std::array<pollfd, 4> planes{};
    for (uint32_t i = 0; i < m_buffer.count; ++i) {
        planes[i] = {m_buffer.planes[i].fd.get(), POLLIN, 0};
    }
    const auto used = std::span(planes).first(m_buffer.count);
    return poll(used.data(), used.size(), 0) == static_cast<int>(used.size()) &&
        std::ranges::all_of(used, [](const pollfd &plane) { return plane.revents & POLLIN; });
}

const DmaBuffer &DmaBufImage::buffer() const
{
    return m_buffer;
}

const DmaTexture *DmaBufImage::texture() const
{
    return m_texture.get();
}
}
