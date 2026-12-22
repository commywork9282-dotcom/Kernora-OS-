// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "image.h"

#include <algorithm>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr int32_t largestSide = 16384;
constexpr size_t usualCopies = 3;
constexpr size_t mostCopies = 8;

using Held = std::shared_ptr<Image>;

const struct wl_buffer_interface bufferCalls = {
    .destroy = letGo,
};

struct PoolObject {
    explicit PoolObject(wl_resource *made, kdp::UniqueFd file)
        : resource(made)
        , pool(std::make_shared<Pool>(std::move(file)))
    {
    }
    void create_buffer(uint32_t id, int32_t offset, int32_t width, int32_t height, int32_t stride, uint32_t format)
    {
        if (format != WL_SHM_FORMAT_ARGB8888 && format != WL_SHM_FORMAT_XRGB8888) {
            wl_resource_post_error(resource, WL_SHM_ERROR_INVALID_FORMAT, "unknown format");
            return;
        }
        if (offset < 0 || offset % 4 || width <= 0 || height <= 0 || width > largestSide || height > largestSide || stride % 4 || stride / 4 < width
            || int64_t{offset} + int64_t{stride} * height > pool->size) {
            wl_resource_post_error(resource, WL_SHM_ERROR_INVALID_STRIDE, "the buffer does not fit the pool");
            return;
        }
        const Shape shape{offset, width, height, stride, format == WL_SHM_FORMAT_ARGB8888 ? DRM_FORMAT_ARGB8888 : DRM_FORMAT_XRGB8888};
        Image::shared(Client::of(resource), pool, shape)->give(id, 1);
    }
    void resize(int32_t size)
    {
        if (size < pool->size) {
            wl_resource_post_error(resource, WL_SHM_ERROR_INVALID_FD, "a pool cannot shrink");
            return;
        }
        pool->size = size;
    }

    wl_resource *resource;
    std::shared_ptr<Pool> pool;
};

const struct wl_shm_pool_interface poolCalls = {
    .create_buffer = on<&PoolObject::create_buffer>,
    .destroy = letGo,
    .resize = on<&PoolObject::resize>,
};

void createPool(wl_client *client, wl_resource *memory, uint32_t id, int32_t fd, int32_t size)
{
    kdp::UniqueFd file(fd);
    if (size <= 0) {
        wl_resource_post_error(memory, WL_SHM_ERROR_INVALID_STRIDE, "a pool cannot be empty");
        return;
    }
    PoolObject *made = make<PoolObject>(client, wl_shm_pool_interface, &poolCalls, wl_resource_get_version(memory), id, std::move(file));
    if (made) {
        made->pool->size = size;
    }
}

const struct wl_shm_interface memoryCalls = {
    .create_pool = createPool,
    .release = letGo,
};

bool holds(int file, int64_t bytes)
{
    struct stat info {};
    return fstat(file, &info) == 0 && info.st_size >= bytes;
}
}

Pool::Pool(kdp::UniqueFd given)
    : file(std::move(given))
{
    const int seals = fcntl(file.get(), F_GET_SEALS);
    shared = seals >= 0 && (seals & F_SEAL_SHRINK || fcntl(file.get(), F_ADD_SEALS, F_SEAL_SHRINK) == 0);
}

void Image::announce(wl_display *display)
{
    wl_global_create(display, &wl_shm_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        if (wl_resource *resource = makePlain(client, wl_shm_interface, &memoryCalls, static_cast<int>(version), id)) {
            wl_shm_send_format(resource, WL_SHM_FORMAT_ARGB8888);
            wl_shm_send_format(resource, WL_SHM_FORMAT_XRGB8888);
        }
    });
}

std::shared_ptr<Image> Image::of(wl_resource *buffer)
{
    const Held *held = from<Held>(buffer);
    return held ? *held : nullptr;
}

Image::Image(Client &client, int32_t width, int32_t height)
    : m_client(client)
    , m_shape{0, width, height, 0, 0}
{
}

std::shared_ptr<Image> Image::shared(Client &client, std::shared_ptr<Pool> pool, const Shape &shape)
{
    std::shared_ptr<Image> image(new Image(client, shape.width, shape.height));
    image->m_pool = std::move(pool);
    image->m_shape = shape;
    return image;
}

std::shared_ptr<Image> Image::graphics(Client &client, uint32_t buffer, int32_t width, int32_t height, std::function<void()> refused)
{
    std::shared_ptr<Image> image(new Image(client, width, height));
    image->m_buffer = buffer;
    image->m_refused = std::move(refused);
    client.display().listen(buffer, static_cast<kdp::BufferEvents *>(image.get()));
    return image;
}

Image::~Image()
{
    if (m_buffer) {
        m_client.display().destroy(m_buffer);
    }
}

bool Image::give(uint32_t id, int version)
{
    m_resource = makePlain(m_client.wayland(), wl_buffer_interface, &bufferCalls, version, id, nullptr, [](wl_resource *resource) {
        const std::unique_ptr<Held> held(from<Held>(resource));
        if (held) {
            (*held)->m_resource = nullptr;
        }
    });
    if (!m_resource) {
        return false;
    }
    wl_resource_set_user_data(m_resource, new Held(shared_from_this()));
    return true;
}

wl_resource *Image::resource() const
{
    return m_resource;
}

int32_t Image::width() const
{
    return m_shape.width;
}

int32_t Image::height() const
{
    return m_shape.height;
}

bool Image::copied() const
{
    return m_pool && !m_pool->shared;
}

const Shape &Image::shape() const
{
    return m_shape;
}

const Pool *Image::pool() const
{
    return m_pool.get();
}

uint32_t Image::use()
{
    if (!m_buffer && m_pool) {
        const int64_t end = int64_t{m_shape.offset} + int64_t{m_shape.stride} * m_shape.height;
        if (!holds(m_pool->file.get(), end)) {
            m_client.fail("a shared memory file is smaller than its pool");
            return 0;
        }
        m_buffer = m_client.display().allocate_id(kdp::ObjectType::buffer);
        kdp::connection::create_shm_buffer(m_client.channel(), Client::home, m_buffer, kdp::UniqueFd(fcntl(m_pool->file.get(), F_DUPFD_CLOEXEC, 0)),
                                           static_cast<uint32_t>(m_shape.offset), static_cast<uint32_t>(m_shape.width), static_cast<uint32_t>(m_shape.height),
                                           static_cast<uint32_t>(m_shape.stride), m_shape.format);
        m_client.display().listen(m_buffer, static_cast<kdp::BufferEvents *>(this));
    }
    m_busy = true;
    return m_buffer;
}

void Image::letGo()
{
    if (!m_busy && m_resource) {
        wl_buffer_send_release(m_resource);
    }
}

void Image::released()
{
    m_busy = false;
    letGo();
}

void Image::failed()
{
    if (m_refused) {
        std::exchange(m_refused, nullptr)();
    }
}

struct Copies::Copy final : kdp::BufferEvents {
    Copy(Client &owner, kdp::ShmBuffer given, const Shape &shape)
        : client(owner)
        , memory(std::move(given))
        , id(owner.display().allocate_id(kdp::ObjectType::buffer))
        , stale(Box::of(0, 0, shape.width, shape.height))
    {
        kdp::connection::create_shm_buffer(client.channel(), Client::home, id, memory.duplicate_fd(), 0, static_cast<uint32_t>(shape.width),
                                           static_cast<uint32_t>(shape.height), static_cast<uint32_t>(shape.stride), shape.format);
        client.display().listen(id, static_cast<kdp::BufferEvents *>(this));
    }
    ~Copy() override
    {
        client.display().destroy(id);
    }
    void released() override
    {
        busy = false;
    }
    void failed() override
    {
    }

    Client &client;
    kdp::ShmBuffer memory;
    uint32_t id;
    Box stale;
    bool busy = false;
    uint64_t used = 0;
};

Copies::Copies(Client &client)
    : m_client(client)
{
}

Copies::~Copies() = default;

void Copies::damage(const Box &rows)
{
    for (const std::unique_ptr<Copy> &copy : m_copies) {
        copy->stale = copy->stale.joined(rows);
    }
}

uint32_t Copies::take(Image &image)
{
    Shape shape = image.shape();
    const int64_t start = shape.offset;
    shape.offset = 0;
    if (shape != m_shape) {
        m_copies.clear();
        m_shape = shape;
    }
    auto free = std::ranges::find_if(m_copies, [](const std::unique_ptr<Copy> &copy) {
        return !copy->busy;
    });
    if (free == m_copies.end() && m_copies.size() < mostCopies) {
        std::optional<kdp::ShmBuffer> memory = kdp::ShmBuffer::create(static_cast<size_t>(shape.stride) * static_cast<size_t>(shape.height));
        if (!memory) {
            m_client.fail("no memory for a picture");
            return 0;
        }
        m_copies.push_back(std::make_unique<Copy>(m_client, std::move(*memory), shape));
        free = m_copies.end() - 1;
    }
    if (free == m_copies.end()) {
        free = std::ranges::max_element(m_copies, {}, &Copy::used);
    }

    uint64_t last = 0;
    for (const std::unique_ptr<Copy> &copy : m_copies) {
        last = std::max(last, copy->used);
    }
    Copy &copy = **free;
    const Box rows = copy.stale.cut(Box::of(0, 0, shape.width, shape.height));
    int64_t at = rows.top * shape.stride;
    const int64_t end = rows.bottom * shape.stride;
    while (at < end) {
        const ssize_t got = pread(image.pool()->file.get(), copy.memory.data().data() + at, static_cast<size_t>(end - at), start + at);
        if (got <= 0) {
            m_client.fail("a shared memory file is smaller than its pool");
            return 0;
        }
        at += got;
    }
    copy.stale = {};
    copy.busy = true;
    copy.used = last + 1;
    const uint32_t id = copy.id;
    while (m_copies.size() > usualCopies) {
        const auto spare = std::ranges::find_if(m_copies, [](const std::unique_ptr<Copy> &other) {
            return !other->busy;
        });
        if (spare == m_copies.end()) {
            break;
        }
        m_copies.erase(spare);
    }
    return id;
}
}
