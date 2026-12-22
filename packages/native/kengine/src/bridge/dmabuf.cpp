// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dmabuf.h"

#include "bridge.h"
#include "image.h"
#include "resource.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <linux-dmabuf-v1-server.h>
#include <optional>
#include <sys/types.h>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr uint32_t mostPairs = 65535;
constexpr uint32_t mostPlanes = 4;
constexpr int32_t largestSide = 16384;

class Bytes
{
public:
    Bytes(const void *data, size_t size)
    {
        wl_array_init(&m_array);
        if (void *place = wl_array_add(&m_array, size)) {
            std::memcpy(place, data, size);
        }
    }
    ~Bytes()
    {
        wl_array_release(&m_array);
    }
    Bytes(const Bytes &) = delete;
    Bytes &operator=(const Bytes &) = delete;
    wl_array *get()
    {
        return &m_array;
    }

private:
    wl_array m_array;
};

class Parameters final : public Linked<Parameters>
{
public:
    Parameters(wl_resource *resource, const Dmabuf &dmabuf)
        : Linked(this)
        , m_resource(resource)
        , m_client(Client::of(resource))
        , m_dmabuf(dmabuf)
    {
    }
    void add(int32_t fd, uint32_t number, uint32_t offset, uint32_t stride, uint32_t high, uint32_t low)
    {
        kdp::UniqueFd file(fd);
        const uint64_t modifier = uint64_t{high} << 32 | low;
        if (m_used) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_ALREADY_USED, "the parameters were used already");
        } else if (number >= mostPlanes) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_PLANE_IDX, "too many planes");
        } else if (m_planes[number]) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_PLANE_SET, "the plane is there already");
        } else if (m_modifier && *m_modifier != modifier) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_FORMAT, "all planes have one modifier");
        } else {
            m_modifier = modifier;
            m_planes[number] = Plane{std::move(file), offset, stride};
        }
    }
    void create(int32_t width, int32_t height, uint32_t format, uint32_t flags)
    {
        const uint32_t buffer = build(width, height, format, flags);
        if (!buffer) {
            if (m_used && !m_wrong) {
                zwp_linux_buffer_params_v1_send_failed(m_resource);
            }
            return;
        }
        auto failed = std::make_shared<bool>(false);
        std::shared_ptr<Image> image = Image::graphics(m_client, buffer, width, height, [failed] { *failed = true; });
        m_client.after([params = link(), image, failed] {
            if (!params) {
                return;
            }
            if (!*failed && image->give(0, 1)) {
                zwp_linux_buffer_params_v1_send_created(params->m_resource, image->resource());
            } else {
                zwp_linux_buffer_params_v1_send_failed(params->m_resource);
            }
        });
    }
    void create_immed(uint32_t id, int32_t width, int32_t height, uint32_t format, uint32_t flags)
    {
        const uint32_t buffer = build(width, height, format, flags);
        if (!buffer) {
            if (!m_wrong) {
                refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_WL_BUFFER, "the picture cannot be used");
            }
            return;
        }
        Image::graphics(m_client, buffer, width, height, [params = link(), &client = m_client] {
            if (params) {
                params->refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_WL_BUFFER, "a dma-buf cannot be used");
            } else {
                client.fail("a dma-buf cannot be used");
            }
        })->give(id, 1);
    }

private:
    struct Plane {
        kdp::UniqueFd file;
        uint32_t offset = 0;
        uint32_t stride = 0;
    };
    void refuse(uint32_t code, const char *why)
    {
        m_wrong = true;
        wl_resource_post_error(m_resource, code, "%s", why);
    }
    uint32_t build(int32_t width, int32_t height, uint32_t format, uint32_t flags)
    {
        if (m_used) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_ALREADY_USED, "the parameters were used already");
            return 0;
        }
        m_used = true;
        uint32_t count = 0;
        while (count < mostPlanes && m_planes[count]) {
            ++count;
        }
        const auto later = std::find_if(m_planes.begin() + count, m_planes.end(), [](const std::optional<Plane> &plane) { return plane.has_value(); });
        if (count == 0 || later != m_planes.end()) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INCOMPLETE, "a plane is missing");
            return 0;
        }
        if (width <= 0 || height <= 0) {
            refuse(ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_DIMENSIONS, "bad size");
            return 0;
        }
        if (flags || width > largestSide || height > largestSide || !m_dmabuf.knows(format, *m_modifier)) {
            return 0;
        }
        const uint32_t buffer = m_client.display().allocate_id(kdp::ObjectType::buffer);
        kdp::connection::create_dmabuf_buffer(m_client.channel(), Client::home, buffer, static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, *m_modifier,
                                              count);
        for (uint32_t i = 0; i < count; ++i) {
            kdp::buffer::plane(m_client.channel(), buffer, std::move(m_planes[i]->file), m_planes[i]->offset, m_planes[i]->stride);
        }
        return buffer;
    }

    wl_resource *m_resource;
    Client &m_client;
    const Dmabuf &m_dmabuf;
    std::array<std::optional<Plane>, mostPlanes> m_planes;
    std::optional<uint64_t> m_modifier;
    bool m_used = false;
    bool m_wrong = false;
};

const struct zwp_linux_buffer_params_v1_interface parameterCalls = {
    .destroy = letGo,
    .add = on<&Parameters::add>,
    .create = on<&Parameters::create>,
    .create_immed = on<&Parameters::create_immed>,
};

const struct zwp_linux_dmabuf_feedback_v1_interface feedbackCalls = {
    .destroy = letGo,
};

void giveFeedback(wl_client *client, wl_resource *manager, uint32_t id)
{
    if (wl_resource *feedback = makePlain(client, zwp_linux_dmabuf_feedback_v1_interface, &feedbackCalls, wl_resource_get_version(manager), id)) {
        from<Dmabuf>(manager)->describe(feedback);
    }
}

const struct zwp_linux_dmabuf_v1_interface managerCalls = {
    .destroy = letGo,
    .create_params =
        [](wl_client *client, wl_resource *manager, uint32_t id) {
            make<Parameters>(client, zwp_linux_buffer_params_v1_interface, &parameterCalls, wl_resource_get_version(manager), id, *from<Dmabuf>(manager));
        },
    .get_default_feedback = giveFeedback,
    .get_surface_feedback = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *) { giveFeedback(client, manager, id); },
};
}

std::unique_ptr<Dmabuf> Dmabuf::read(uint64_t device, kdp::UniqueFd table, uint32_t count)
{
    static_assert(sizeof(Pair) == 16);
    if (count == 0 || count > mostPairs) {
        return nullptr;
    }
    auto made = std::make_unique<Dmabuf>();
    made->m_device = device;
    made->m_table = std::move(table);
    made->m_pairs.resize(count);
    const size_t bytes = count * sizeof(Pair);
    if (pread(made->m_table.get(), made->m_pairs.data(), bytes, 0) != static_cast<ssize_t>(bytes)) {
        return nullptr;
    }
    return made;
}

void Dmabuf::announce(wl_display *display)
{
    wl_global_create(display, &zwp_linux_dmabuf_v1_interface, 4, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        auto *dmabuf = static_cast<Dmabuf *>(data);
        if (wl_resource *resource = makePlain(client, zwp_linux_dmabuf_v1_interface, &managerCalls, static_cast<int>(version), id, dmabuf)) {
            dmabuf->list(resource);
        }
    });
}

bool Dmabuf::knows(uint32_t format, uint64_t modifier) const
{
    return std::ranges::any_of(m_pairs, [&](const Pair &pair) { return pair.format == format && pair.modifier == modifier; });
}

void Dmabuf::describe(wl_resource *feedback) const
{
    const dev_t device = m_device;
    std::vector<uint16_t> all(m_pairs.size());
    for (size_t i = 0; i < all.size(); ++i) {
        all[i] = static_cast<uint16_t>(i);
    }
    zwp_linux_dmabuf_feedback_v1_send_format_table(feedback, m_table.get(), static_cast<uint32_t>(m_pairs.size() * sizeof(Pair)));
    zwp_linux_dmabuf_feedback_v1_send_main_device(feedback, Bytes(&device, sizeof(device)).get());
    zwp_linux_dmabuf_feedback_v1_send_tranche_target_device(feedback, Bytes(&device, sizeof(device)).get());
    zwp_linux_dmabuf_feedback_v1_send_tranche_flags(feedback, 0);
    zwp_linux_dmabuf_feedback_v1_send_tranche_formats(feedback, Bytes(all.data(), all.size() * sizeof(uint16_t)).get());
    zwp_linux_dmabuf_feedback_v1_send_tranche_done(feedback);
    zwp_linux_dmabuf_feedback_v1_send_done(feedback);
}

void Dmabuf::list(wl_resource *manager) const
{
    const int version = wl_resource_get_version(manager);
    if (version >= ZWP_LINUX_DMABUF_V1_GET_DEFAULT_FEEDBACK_SINCE_VERSION) {
        return;
    }
    uint32_t last = 0;
    for (const Pair &pair : m_pairs) {
        if (version >= ZWP_LINUX_DMABUF_V1_MODIFIER_SINCE_VERSION) {
            zwp_linux_dmabuf_v1_send_modifier(manager, pair.format, static_cast<uint32_t>(pair.modifier >> 32), static_cast<uint32_t>(pair.modifier));
        } else if (pair.format != last) {
            zwp_linux_dmabuf_v1_send_format(manager, pair.format);
        }
        last = pair.format;
    }
}
}
