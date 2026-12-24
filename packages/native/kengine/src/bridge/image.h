// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"
#include "region.h"

#include <memory>
#include <vector>

namespace bridge
{
struct Pool {
    explicit Pool(kdp::UniqueFd given);
    kdp::UniqueFd file;
    bool shared = false;
    int64_t size = 0;
};

struct Shape {
    int32_t offset = 0;
    int32_t width = 0;
    int32_t height = 0;
    int32_t stride = 0;
    uint32_t format = 0;
    bool operator==(const Shape &) const = default;
};

class Image final : public std::enable_shared_from_this<Image>, private kdp::BufferEvents
{
public:
    static void announce(wl_display *display);
    static std::shared_ptr<Image> of(wl_resource *buffer);
    static std::shared_ptr<Image> shared(Client &client, std::shared_ptr<Pool> pool, const Shape &shape);
    static std::shared_ptr<Image> graphics(Client &client, uint32_t buffer, int32_t width, int32_t height, std::function<void()> refused);
    ~Image() override;

    bool give(uint32_t id, int version);
    wl_resource *resource() const;
    int32_t width() const;
    int32_t height() const;
    bool copied() const;
    bool ofGraphics() const;
    const Shape &shape() const;
    const Pool *pool() const;
    uint32_t use();
    void letGo();

private:
    Image(Client &client, int32_t width, int32_t height);
    void released() override;
    void failed() override;

    Client &m_client;
    std::shared_ptr<Pool> m_pool;
    Shape m_shape;
    std::function<void()> m_refused;
    wl_resource *m_resource = nullptr;
    uint32_t m_buffer = 0;
    bool m_busy = false;
};

class Copies
{
public:
    explicit Copies(Client &client);
    ~Copies();
    void damage(const Box &rows);
    uint32_t take(Image &image);

private:
    struct Copy;
    Client &m_client;
    Shape m_shape;
    std::vector<std::unique_ptr<Copy>> m_copies;
};
}
