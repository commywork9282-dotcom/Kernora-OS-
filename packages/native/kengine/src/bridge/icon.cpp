// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "icon.h"

#include "image.h"
#include "shell.h"
#include "text.h"

#include <cerrno>
#include <cmath>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <limits>
#include <map>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xdg-toplevel-icon-v1-server.h>

namespace bridge
{
kdp::UniqueFd iconMemory(std::span<const std::byte> pixels)
{
    kdp::UniqueFd memory(memfd_create("kdp-icon", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (!memory || pixels.empty()) {
        return {};
    }
    while (!pixels.empty()) {
        const ssize_t written = write(memory.get(), pixels.data(), pixels.size());
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return {};
        }
        pixels = pixels.subspan(static_cast<size_t>(written));
    }
    if (fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL) < 0) {
        return {};
    }
    return memory;
}

namespace
{
class Icon
{
public:
    explicit Icon(wl_resource *resource) : m_resource(resource) {}

    void set_name(const char *name)
    {
        if (mutableIcon()) {
            m_name = cleaned(name);
        }
    }

    void add_buffer(wl_resource *buffer, int32_t scale)
    {
        if (!mutableIcon()) {
            return;
        }
        auto image = Image::of(buffer);
        if (!image || !image->pool() || image->width() != image->height() || image->width() > 512
            || scale < 1 || scale > 512 || (m_buffers.size() >= 32 && !m_buffers.contains({image->width(), scale}))) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_INVALID_BUFFER, "bad icon buffer");
            return;
        }
        m_buffers.insert_or_assign({image->width(), scale}, std::move(image));
    }

    std::shared_ptr<WindowIcon> assign()
    {
        if (m_assigned) {
            return m_assigned;
        }
        m_assigned = std::make_shared<WindowIcon>();
        m_assigned->name = m_name;
        std::shared_ptr<Image> best;
        float score = std::numeric_limits<float>::infinity();
        for (const auto &[dimensions, image] : m_buffers) {
            if (!image->resource()) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_NO_BUFFER, "the icon buffer is gone");
                return m_assigned;
            }
            const float distance = std::abs(48.f - static_cast<float>(dimensions.first) / dimensions.second);
            if (distance <= score) {
                best = image;
                score = distance;
            }
        }
        if (best) {
            picture(*best);
        }
        return m_assigned;
    }

private:
    bool mutableIcon()
    {
        if (m_assigned) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_IMMUTABLE, "the icon is already assigned");
        }
        return !m_assigned;
    }

    void picture(const Image &best)
    {
        const auto &shape = best.shape();
        const size_t stride = shape.width * 4;
        std::vector<uint32_t> pixels(static_cast<size_t>(shape.width) * shape.height);
        char *dest = reinterpret_cast<char *>(pixels.data());
        for (int32_t row = 0; row < shape.height; ++row) {
            const off_t offset = static_cast<off_t>(shape.offset) + static_cast<off_t>(row) * shape.stride;
            if (pread(best.pool()->file.get(), dest + row * stride, stride, offset) != static_cast<ssize_t>(stride)) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_INVALID_BUFFER, "the icon buffer is truncated");
                return;
            }
        }
        if (shape.format == DRM_FORMAT_XRGB8888) {
            for (auto &pixel : pixels) {
                pixel |= 0xff000000;
            }
        }
        m_assigned->picture = iconMemory(std::as_bytes(std::span(pixels)));
        m_assigned->width = shape.width;
        m_assigned->height = shape.height;
    }

    wl_resource *m_resource;
    std::string m_name;
    std::map<std::pair<int32_t, int32_t>, std::shared_ptr<Image>> m_buffers;
    std::shared_ptr<WindowIcon> m_assigned;
};

const struct xdg_toplevel_icon_v1_interface iconCalls = {
    .destroy = letGo,
    .set_name = on<&Icon::set_name>,
    .add_buffer = on<&Icon::add_buffer>,
};
const struct xdg_toplevel_icon_manager_v1_interface managerCalls = {
    .destroy = letGo,
    .create_icon = [](wl_client *client, wl_resource *, uint32_t id) {
        make<Icon>(client, xdg_toplevel_icon_v1_interface, &iconCalls, 1, id);
    },
    .set_icon = [](wl_client *, wl_resource *, wl_resource *toplevel, wl_resource *icon) {
        if (ShellSurface *shell = ShellSurface::fromToplevel(toplevel)) {
            auto *chosen = from<Icon>(icon);
            shell->stageIcon(chosen ? chosen->assign() : nullptr);
        }
    },
};

void bind(wl_client *client, void *, uint32_t, uint32_t id)
{
    if (auto *resource = makePlain(client, xdg_toplevel_icon_manager_v1_interface, &managerCalls, 1, id)) {
        xdg_toplevel_icon_manager_v1_send_icon_size(resource, 48);
        xdg_toplevel_icon_manager_v1_send_done(resource);
    }
}
}

void announceIcons(wl_display *display)
{
    wl_global_create(display, &xdg_toplevel_icon_manager_v1_interface, 1, nullptr, bind);
}
}
