// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camera.h"

#include "desk.h"

#include <cmath>
#include <utility>

namespace desk
{
namespace
{
constexpr uint32_t withCursor = 1;
constexpr int largestSide = 16384;
}

Camera::Camera(Desk &desk)
    : m_desk(desk)
    , m_id(desk.display().allocate_id(kdp::ObjectType::capture))
{
    desk.display().listen(m_id, static_cast<kdp::CaptureEvents *>(this));
    kdp::connection::get_capture(desk.channel(), Desk::home, m_id);
}

Camera::~Camera()
{
    m_desk.display().destroy(m_id);
}

uint32_t Camera::id() const
{
    return m_id;
}

template<typename Ask>
void Camera::take(const QSizeF &size, qreal scale, Taken taken, Ask ask)
{
    const QSize pixels(qRound(size.width() * scale), qRound(size.height() * scale));
    std::optional<kdp::ShmBuffer> memory;
    if (!pixels.isEmpty() && pixels.width() <= largestSide && pixels.height() <= largestSide) {
        memory = kdp::ShmBuffer::create(static_cast<size_t>(pixels.width()) * static_cast<size_t>(pixels.height()) * 4);
    }
    if (!memory) {
        taken({});
        return;
    }
    auto shot = std::make_shared<Shot>();
    shot->memory = std::make_unique<kdp::ShmBuffer>(std::move(*memory));
    shot->size = pixels;
    shot->scale = scale;
    shot->taken = std::move(taken);
    m_shots.insert(++m_last, shot);
    ask(m_last, shot->memory->duplicate_fd(), static_cast<uint32_t>(pixels.width()), static_cast<uint32_t>(pixels.height()));
    m_desk.flushLater();
}

void Camera::area(const QRectF &place, qreal scale, bool cursor, Taken taken)
{
    take(place.size(), scale, std::move(taken), [&](uint32_t number, kdp::UniqueFd memory, uint32_t width, uint32_t height) {
        kdp::capture::area(m_desk.channel(), m_id, number, std::move(memory), width, height, width * 4, static_cast<float>(place.x()), static_cast<float>(place.y()),
                           static_cast<float>(scale), cursor ? withCursor : 0);
    });
}

void Camera::window(uint32_t window, const QSizeF &size, qreal scale, Taken taken)
{
    take(size, scale, std::move(taken), [&](uint32_t number, kdp::UniqueFd memory, uint32_t width, uint32_t height) {
        kdp::capture::window(m_desk.channel(), m_id, number, std::move(memory), width, height, width * 4, window, static_cast<float>(scale));
    });
}

void Camera::watch(uint32_t window)
{
    if (++m_watched[window] == 1) {
        kdp::capture::watch(m_desk.channel(), m_id, window, 1);
        m_desk.flushLater();
    }
}

void Camera::unwatch(uint32_t window)
{
    const auto at = m_watched.find(window);
    if (at != m_watched.end() && --*at == 0) {
        m_watched.erase(at);
        kdp::capture::watch(m_desk.channel(), m_id, window, 0);
        m_desk.flushLater();
    }
}

void Camera::done(uint32_t number, uint64_t)
{
    if (const std::shared_ptr<Shot> shot = m_shots.take(number)) {
        auto *memory = shot->memory.release();
        QImage picture(
            reinterpret_cast<uchar *>(memory->data().data()), shot->size.width(), shot->size.height(), static_cast<qsizetype>(shot->size.width()) * 4,
            QImage::Format_ARGB32_Premultiplied,
            [](void *kept) {
                delete static_cast<kdp::ShmBuffer *>(kept);
            },
            memory);
        picture.setDevicePixelRatio(shot->scale);
        shot->taken(picture);
    }
}

void Camera::failed(uint32_t number)
{
    if (const std::shared_ptr<Shot> shot = m_shots.take(number)) {
        shot->taken({});
    }
}

void Camera::changed(uint32_t window)
{
    Q_EMIT contentChanged(window);
}
}
