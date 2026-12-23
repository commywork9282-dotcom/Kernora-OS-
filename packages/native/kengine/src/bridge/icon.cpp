// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "icon.h"

#include "image.h"
#include "pictures.h"
#include "shell.h"
#include "text.h"

#include <algorithm>
#include <drm_fourcc.h>
#include <unistd.h>
#include <vector>
#include <xdg-toplevel-icon-v1-server.h>

namespace bridge
{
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
        if (!image || !image->pool() || image->width() != image->height() || scale < 1) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_INVALID_BUFFER, "bad icon buffer");
            return;
        }
        const Sample sample{std::move(image), scale};
        const auto same = std::ranges::find_if(m_samples, [&](const Sample &each) {
            return each.scale == scale && each.image->width() == sample.image->width();
        });
        if (same != m_samples.end()) {
            *same = sample;
        } else if (m_samples.size() < mostPictures) {
            m_samples.push_back(sample);
        }
    }

    std::shared_ptr<WindowIcon> assign()
    {
        if (m_assigned) {
            return m_assigned;
        }
        m_assigned = std::make_shared<WindowIcon>();
        m_assigned->name = m_name;
        std::vector<uint32_t> points;
        Pictures pictures;
        for (const Sample &sample : m_samples) {
            if (!sample.image->resource()) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_NO_BUFFER, "the icon buffer is gone");
                return m_assigned;
            }
            const auto side = static_cast<uint32_t>(sample.image->width());
            const auto scale = static_cast<uint32_t>(sample.scale);
            if (side > largestPicture || scale > largestPicture || points.size() + uint64_t{side} * side > mostPicturePoints) {
                continue;
            }
            if (!read(*sample.image, points)) {
                wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_INVALID_BUFFER, "the icon buffer is truncated");
                return m_assigned;
            }
            pictures.sizes.push_back({side, side, scale});
        }
        pictures.memory = sealedMemory(std::as_bytes(std::span(points)));
        if (pictures.memory) {
            m_assigned->pictures = std::make_shared<Pictures>(std::move(pictures));
        }
        return m_assigned;
    }

private:
    struct Sample {
        std::shared_ptr<Image> image;
        int32_t scale;
    };

    bool mutableIcon()
    {
        if (m_assigned) {
            wl_resource_post_error(m_resource, XDG_TOPLEVEL_ICON_V1_ERROR_IMMUTABLE, "the icon is already assigned");
        }
        return !m_assigned;
    }

    static bool read(const Image &image, std::vector<uint32_t> &points)
    {
        const Shape &shape = image.shape();
        const auto width = static_cast<size_t>(shape.width);
        const size_t start = points.size();
        points.resize(start + width * static_cast<size_t>(shape.height));
        const std::span<uint32_t> added = std::span(points).subspan(start);
        for (int32_t row = 0; row < shape.height; ++row) {
            const std::span<std::byte> line = std::as_writable_bytes(added.subspan(width * static_cast<size_t>(row), width));
            const off_t offset = static_cast<off_t>(shape.offset) + static_cast<off_t>(row) * shape.stride;
            if (pread(image.pool()->file.get(), line.data(), line.size(), offset) != static_cast<ssize_t>(line.size())) {
                return false;
            }
        }
        if (shape.format == DRM_FORMAT_XRGB8888) {
            for (uint32_t &point : added) {
                point |= 0xff000000;
            }
        }
        return true;
    }

    wl_resource *m_resource;
    std::string m_name;
    std::vector<Sample> m_samples;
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
        xdg_toplevel_icon_manager_v1_send_icon_size(resource, 96);
        xdg_toplevel_icon_manager_v1_send_done(resource);
    }
}
}

void announceIcons(wl_display *display)
{
    wl_global_create(display, &xdg_toplevel_icon_manager_v1_interface, 1, nullptr, bind);
}
}
