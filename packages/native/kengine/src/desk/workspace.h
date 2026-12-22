// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "stage.h"

#include <QElapsedTimer>
#include <QQmlEngine>

namespace KWin
{
class Workspace final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<KWin::Window *> stackingOrder READ stackingOrder NOTIFY stackingOrderChanged)
    Q_PROPERTY(QList<KWin::Window *> windows READ windows NOTIFY windowsChanged)
    Q_PROPERTY(KWin::Window *activeWindow READ activeWindow WRITE setActiveWindow NOTIFY windowActivated)
    Q_PROPERTY(QList<KWin::Output *> screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(KWin::Output *activeScreen READ activeScreen NOTIFY screensChanged)
    Q_PROPERTY(QList<KWin::VirtualDesktop *> desktops READ desktops NOTIFY desktopsChanged)
    Q_PROPERTY(KWin::VirtualDesktop *currentDesktop READ currentDesktop WRITE setCurrentDesktop NOTIFY currentDesktopChanged)
    Q_PROPERTY(QStringList activities READ activities CONSTANT)
    Q_PROPERTY(QString currentActivity READ currentActivity CONSTANT)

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

    explicit Workspace(Stage &stage);

    QList<KWin::Window *> stackingOrder() const;
    KWin::Window *activeWindow() const;
    void setActiveWindow(KWin::Window *window);
    QList<KWin::Output *> screens() const;
    KWin::Output *activeScreen() const;
    QList<KWin::VirtualDesktop *> desktops() const;
    KWin::VirtualDesktop *currentDesktop() const;
    void setCurrentDesktop(KWin::VirtualDesktop *desktop);
    QStringList activities() const;
    QString currentActivity() const;
    QList<KWin::Window *> windows() const;

    Q_INVOKABLE QList<KWin::Window *> windowList() const;
    Q_INVOKABLE void createDesktop(int position, const QString &name);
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
    void windowsChanged();
    void desktopsChanged();
    void currentDesktopChanged(KWin::VirtualDesktop *previous, KWin::Output *output);
    void windowAdded(KWin::Window *window);
    void windowRemoved(KWin::Window *window);
    void windowActivated(KWin::Window *window);
    void screensChanged();

private:
    void quickTile(uint32_t side);
    QRectF area(ClientAreaOption option, const Output *output) const;

    Stage &m_stage;
    QElapsedTimer m_lastTile;
    uint32_t m_lastSide = 0;
};

void registerModule(Stage &stage);
}
