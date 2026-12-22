// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"

#include <QElapsedTimer>
#include <QQmlEngine>

namespace KWin
{
class Output final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QRectF geometry READ geometry CONSTANT)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio CONSTANT)

public:
    Output(uint32_t name, const desk::Screen &screen, QObject *parent);
    uint32_t name() const;
    QRectF geometry() const;
    qreal devicePixelRatio() const;

private:
    uint32_t m_name;
    desk::Screen m_screen;
};

class VirtualDesktop final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)

public:
    using QObject::QObject;
    QString id() const;
};

class Workspace final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<KWin::Window *> stackingOrder READ stackingOrder NOTIFY stackingOrderChanged)
    Q_PROPERTY(KWin::Window *activeWindow READ activeWindow WRITE setActiveWindow NOTIFY windowActivated)
    Q_PROPERTY(QList<KWin::Output *> screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(KWin::Output *activeScreen READ activeScreen NOTIFY screensChanged)
    Q_PROPERTY(KWin::VirtualDesktop *currentDesktop READ currentDesktop CONSTANT)

public:
    enum ClientAreaOption {
        PlacementArea,
        MovementArea,
        MaximizeArea,
        MaximizeFullArea,
        FullScreenArea,
        WorkArea,
        FullArea,
        ScreenArea,
    };
    Q_ENUM(ClientAreaOption)

    explicit Workspace(desk::Desk &desk);

    QList<KWin::Window *> stackingOrder() const;
    KWin::Window *activeWindow() const;
    void setActiveWindow(KWin::Window *window);
    QList<KWin::Output *> screens() const;
    KWin::Output *activeScreen() const;
    KWin::VirtualDesktop *currentDesktop() const;

    Q_INVOKABLE QRectF clientArea(KWin::Workspace::ClientAreaOption option, KWin::Window *window) const;
    Q_INVOKABLE QRectF clientArea(KWin::Workspace::ClientAreaOption option, KWin::Output *output, KWin::VirtualDesktop *desktop) const;
    Q_INVOKABLE KWin::Output *screenAt(const QPointF &point) const;

public Q_SLOTS:
    void slotWindowQuickTileLeft();
    void slotWindowQuickTileRight();
    void slotWindowQuickTileTop();
    void slotWindowQuickTileBottom();

Q_SIGNALS:
    void stackingOrderChanged();
    void windowAdded(KWin::Window *window);
    void windowRemoved(KWin::Window *window);
    void windowActivated(KWin::Window *window);
    void screensChanged();

private:
    void readScreens();
    void quickTile(uint32_t side);
    QRectF area(ClientAreaOption option, const Output *output) const;

    desk::Desk &m_desk;
    VirtualDesktop *m_desktop;
    QList<Output *> m_screens;
    QElapsedTimer m_lastTile;
    uint32_t m_lastSide = 0;
};

void registerModule(desk::Desk &desk);
}
