// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QRectF>

#include <functional>
#include <memory>

namespace desk
{
class Desk;

class Camera final : public QObject, private kdp::CaptureEvents
{
    Q_OBJECT

public:
    using Taken = std::function<void(const QImage &picture)>;

    explicit Camera(Desk &desk);
    ~Camera() override;
    uint32_t id() const;

    void area(const QRectF &place, qreal scale, bool cursor, Taken taken);
    void window(uint32_t number, const QSizeF &size, qreal scale, Taken taken);
    void watch(uint32_t window);
    void unwatch(uint32_t window);

Q_SIGNALS:
    void contentChanged(uint32_t window);

private:
    struct Shot {
        std::unique_ptr<kdp::ShmBuffer> memory;
        QSize size;
        qreal scale = 1;
        Taken taken;
    };
    template<typename Ask>
    void take(const QSizeF &size, qreal scale, Taken taken, Ask ask);

    void done(uint32_t number, uint64_t time) override;
    void failed(uint32_t number) override;
    void changed(uint32_t window) override;

    Desk &m_desk;
    uint32_t m_id;
    uint32_t m_last = 0;
    QHash<uint32_t, std::shared_ptr<Shot>> m_shots;
    QHash<uint32_t, int> m_watched;
};
}
