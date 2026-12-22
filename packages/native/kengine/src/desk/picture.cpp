// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "picture.h"

#include "desk.h"

#include <drm_fourcc.h>

#include <algorithm>

namespace desk
{
class Pictures::Slot final : private kdp::BufferEvents
{
public:
    Slot(Desk &desk, kdp::ShmBuffer memory, QSize size)
        : m_desk(desk)
        , m_memory(std::move(memory))
        , m_size(size)
        , m_id(desk.display().allocate_id(kdp::ObjectType::buffer))
    {
        desk.display().listen(m_id, static_cast<kdp::BufferEvents *>(this));
        kdp::connection::create_shm_buffer(desk.channel(), Desk::home, m_id, m_memory.duplicate_fd(), 0, static_cast<uint32_t>(size.width()),
                                           static_cast<uint32_t>(size.height()), static_cast<uint32_t>(size.width() * 4), DRM_FORMAT_ARGB8888);
    }
    ~Slot() override
    {
        m_desk.display().destroy(m_id);
    }
    QSize size() const
    {
        return m_size;
    }
    bool busy() const
    {
        return m_busy;
    }
    Drawn use()
    {
        m_busy = true;
        return {QImage(reinterpret_cast<uchar *>(m_memory.data().data()), m_size.width(), m_size.height(), m_size.width() * 4, QImage::Format_ARGB32_Premultiplied), m_id};
    }

private:
    void released() override
    {
        m_busy = false;
    }
    void failed() override
    {
    }

    Desk &m_desk;
    kdp::ShmBuffer m_memory;
    QSize m_size;
    uint32_t m_id;
    bool m_busy = false;
};

Pictures::Pictures(Desk &desk)
    : m_desk(desk)
{
}

Pictures::~Pictures() = default;

Pictures::Drawn Pictures::take(QSize size)
{
    std::erase_if(m_slots, [&](const std::unique_ptr<Slot> &slot) {
        return slot->size() != size;
    });
    const auto free = std::ranges::find_if(m_slots, [](const std::unique_ptr<Slot> &slot) {
        return !slot->busy();
    });
    if (free != m_slots.end()) {
        return (*free)->use();
    }
    if (size.isEmpty()) {
        return {};
    }
    std::optional<kdp::ShmBuffer> memory = kdp::ShmBuffer::create(static_cast<size_t>(size.width()) * static_cast<size_t>(size.height()) * 4);
    if (!memory) {
        return {};
    }
    m_slots.push_back(std::make_unique<Slot>(m_desk, std::move(*memory), size));
    return m_slots.back()->use();
}
}
