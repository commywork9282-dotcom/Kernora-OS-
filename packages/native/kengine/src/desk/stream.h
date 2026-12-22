// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"

#include <QObject>
#include <QRectF>
#include <QSize>

#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace desk
{
class Desk;

class Stream final : public QObject, private kdp::StreamEvents
{
    Q_OBJECT

public:
    struct Plane {
        kdp::UniqueFd memory;
        uint32_t offset = 0;
        uint32_t stride = 0;
    };
    struct Picture {
        QSize size;
        uint32_t format = 0;
        uint64_t modifier = 0;
        bool gpu = false;
        std::vector<Plane> planes;
    };
    struct Frame {
        uint32_t index = 0;
        std::shared_ptr<const Picture> picture;
        QRectF shown;
        QSizeF window;
    };

    Stream(Desk &desk, uint32_t camera, uint32_t window, qreal scale, bool gpu);
    ~Stream() override;

    std::optional<Frame> take();
    bool waiting() const;
    bool knows(uint32_t index) const;
    void release(uint32_t index);

Q_SIGNALS:
    void changed();

private:
    void plane(kdp::UniqueFd memory, uint32_t offset, uint32_t stride) override;
    void buffer(uint32_t index, uint32_t width, uint32_t height, uint32_t format, uint64_t modifier, uint32_t shared) override;
    void forget(uint32_t index) override;
    void frame(uint32_t index, uint64_t time, float x, float y, float width, float height, float windowWidth, float windowHeight) override;
    void ended() override;

    Desk &m_desk;
    uint32_t m_id;
    std::vector<Plane> m_planes;
    std::map<uint32_t, std::shared_ptr<const Picture>> m_pictures;
    std::optional<Frame> m_next;
};
}
