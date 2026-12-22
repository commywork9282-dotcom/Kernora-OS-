// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"
#include "picture.h"

#include <KDecoration3/Decoration>

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QEvent>

#include <array>

namespace desk
{
class Decorations;

class Frame final : public QObject, private PointerTarget
{
    Q_OBJECT

public:
    Frame(Desk &desk, Decorations &decorations, KWin::Window &window, std::shared_ptr<KDecoration3::Decoration> decoration);
    ~Frame() override;

private:
    enum Part {
        Left,
        Middle,
        Right,
        PartCount,
    };

    void paintLater();
    void paint();
    void show(const Pictures::Drawn &drawn, qreal scale);
    void pull();
    void timerEvent(QTimerEvent *event) override;

    void enter(QPointF at) override;
    void leave() override;
    void move(QPointF at) override;
    void press(uint32_t serial, Qt::MouseButton button, Qt::MouseButtons buttons) override;
    void release(Qt::MouseButton button, Qt::MouseButtons buttons) override;
    void hover(QEvent::Type type, QPointF at);
    bool click(QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons);
    QPointF onScreen(QPointF at) const;

    Desk &m_desk;
    Decorations &m_decorations;
    KWin::Window &m_window;
    std::shared_ptr<KDecoration3::Decoration> m_decoration;
    Pictures m_pictures;
    uint32_t m_bar;
    std::array<uint32_t, PartCount> m_parts;
    uint32_t m_transaction;
    bool m_painting = false;
    bool m_given = false;
    QPointF m_at;
    std::optional<std::pair<uint32_t, QPointF>> m_pressed;
    QBasicTimer m_hold;
    QElapsedTimer m_lastClick;
};
}
