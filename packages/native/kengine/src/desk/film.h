// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "stream.h"

#include <QImage>
#include <QPointer>
#include <QQuickWindow>

#include <map>
#include <memory>
#include <vector>

class QOpenGLContext;

namespace desk
{
class Slide
{
public:
    Slide(QOpenGLContext *context, unsigned texture, QSize size);
    ~Slide();
    Slide(const Slide &) = delete;
    Slide &operator=(const Slide &) = delete;

    const unsigned texture;
    const QSize size;

private:
    QOpenGLContext *m_context;
};

class Film final : public QObject
{
    Q_OBJECT

public:
    struct Shot {
        std::shared_ptr<Slide> slide;
        QImage image;
        QRectF shown;
        QSizeF window;
        quint64 count = 0;
    };

    static void use(Desk &desk, uint32_t camera);
    static std::shared_ptr<Film> of(QQuickWindow *view, uint32_t window);

    Film(QQuickWindow *view, uint32_t window);
    ~Film() override;

    bool ready() const;
    void rescale();
    const Shot &develop();

Q_SIGNALS:
    void changed();

private:
    struct Leaving;

    void open();
    void letGo(uint32_t index, int turn);
    void useMemory(int turn);
    void put(const Stream::Frame &frame);
    void sweep();

    QPointer<QQuickWindow> m_view;
    uint32_t m_window;
    bool m_gpu;
    bool m_ready = false;
    int m_turn = 0;
    int m_slidesTurn = 0;
    qreal m_scale = 0;
    std::unique_ptr<Stream> m_stream;
    std::map<uint32_t, std::shared_ptr<Slide>> m_slides;
    std::vector<std::shared_ptr<Leaving>> m_leaving;
    uint32_t m_index = 0;
    Shot m_shot;
};
}
