// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "stream.h"

#include "desk.h"

#include <utility>

namespace desk
{
namespace
{
constexpr uint32_t windowStream = 1;
constexpr uint32_t gpuMemory = 2;
}

Stream::Stream(Desk &desk, uint32_t camera, uint32_t window, qreal scale, bool gpu)
    : m_desk(desk)
    , m_id(desk.display().allocate_id(kdp::ObjectType::stream))
{
    desk.display().listen(m_id, static_cast<kdp::StreamEvents *>(this));
    kdp::capture::stream(desk.channel(), camera, m_id, windowStream, window, 0, 0, 0, 0, static_cast<float>(scale), gpu ? gpuMemory : 0);
    desk.flushLater();
}

Stream::~Stream()
{
    m_desk.display().destroy(m_id);
    m_desk.flushLater();
}

std::optional<Stream::Frame> Stream::take()
{
    return std::exchange(m_next, std::nullopt);
}

bool Stream::waiting() const
{
    return m_next.has_value();
}

bool Stream::knows(uint32_t index) const
{
    return m_pictures.contains(index);
}

void Stream::release(uint32_t index)
{
    kdp::stream::release(m_desk.channel(), m_id, index);
    m_desk.flushLater();
}

void Stream::plane(kdp::UniqueFd memory, uint32_t offset, uint32_t stride)
{
    m_planes.push_back({std::move(memory), offset, stride});
}

void Stream::buffer(uint32_t index, uint32_t width, uint32_t height, uint32_t format, uint64_t modifier, uint32_t shared)
{
    auto picture = std::make_shared<Picture>();
    picture->size = QSize(static_cast<int>(width), static_cast<int>(height));
    picture->format = format;
    picture->modifier = modifier;
    picture->gpu = shared;
    picture->planes = std::exchange(m_planes, {});
    m_pictures.insert_or_assign(index, std::move(picture));
}

void Stream::forget(uint32_t index)
{
    m_pictures.erase(index);
}

void Stream::frame(uint32_t index, uint64_t, float x, float y, float width, float height, float windowWidth, float windowHeight)
{
    const auto at = m_pictures.find(index);
    if (at == m_pictures.end()) {
        return;
    }
    if (m_next) {
        release(m_next->index);
    }
    m_next = Frame{index, at->second, QRectF(x, y, width, height), QSizeF(windowWidth, windowHeight)};
    Q_EMIT changed();
}

void Stream::ended()
{
}
}
