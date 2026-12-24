// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "stage.h"
#include "tiles.h"
#include "virtualdesktop.h"

#include <QElapsedTimer>
#include <QMetaMethod>
#include <QQmlEngine>

#include <functional>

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
    Q_PROPERTY(QList<KWin::Output *> screenOrder READ screenOrder NOTIFY screenOrderChanged)
    Q_PROPERTY(QPoint cursorPos READ cursorPos NOTIFY cursorPosChanged)
    Q_PROPERTY(QSize desktopGridSize READ desktopGridSize NOTIFY desktopsChanged)
    Q_PROPERTY(int desktopGridWidth READ desktopGridWidth NOTIFY desktopsChanged)
    Q_PROPERTY(int desktopGridHeight READ desktopGridHeight NOTIFY desktopsChanged)
    Q_PROPERTY(int workspaceWidth READ workspaceWidth NOTIFY screensChanged)
    Q_PROPERTY(int workspaceHeight READ workspaceHeight NOTIFY screensChanged)
    Q_PROPERTY(QSize workspaceSize READ workspaceSize NOTIFY screensChanged)
    Q_PROPERTY(QSize virtualScreenSize READ workspaceSize NOTIFY screensChanged)
    Q_PROPERTY(QRect virtualScreenGeometry READ virtualScreenGeometry NOTIFY screensChanged)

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

    enum ElectricBorder {
        ElectricTop,
        ElectricTopRight,
        ElectricRight,
        ElectricBottomRight,
        ElectricBottom,
        ElectricBottomLeft,
        ElectricLeft,
        ElectricTopLeft,
        ELECTRIC_COUNT,
        ElectricNone,
    };
    Q_ENUM(ElectricBorder)

    explicit Workspace(Stage &stage);
    static void setRunner(std::function<void(const QByteArray &)> runner);

    QList<KWin::Window *> stackingOrder() const;
    KWin::Window *activeWindow() const;
    void setActiveWindow(KWin::Window *window);
    QList<KWin::Output *> screens() const;
    QList<KWin::Output *> screenOrder() const;
    KWin::Output *activeScreen() const;
    QPoint cursorPos() const;
    QList<KWin::VirtualDesktop *> desktops() const;
    KWin::VirtualDesktop *currentDesktop() const;
    void setCurrentDesktop(KWin::VirtualDesktop *desktop);
    QStringList activities() const;
    QString currentActivity() const;
    QList<KWin::Window *> windows() const;
    QSize desktopGridSize() const;
    int desktopGridWidth() const;
    int desktopGridHeight() const;
    int workspaceWidth() const;
    int workspaceHeight() const;
    QSize workspaceSize() const;
    QRect virtualScreenGeometry() const;

    Q_INVOKABLE QList<KWin::Window *> windowList() const;
    Q_INVOKABLE KWin::TileManager *tilingForScreen(const QString &connector) const;
    Q_INVOKABLE KWin::TileManager *tilingForScreen(KWin::Output *output) const;
    Q_INVOKABLE void createDesktop(int position, const QString &name);
    Q_INVOKABLE QRectF clientArea(KWin::Workspace::ClientAreaOption option, KWin::Window *window) const;
    Q_INVOKABLE QRectF clientArea(KWin::Workspace::ClientAreaOption option, KWin::Output *output, KWin::VirtualDesktop *desktop) const;
    Q_INVOKABLE KWin::Output *screenAt(const QPointF &point) const;
    Q_INVOKABLE void removeDesktop(KWin::VirtualDesktop *desktop);
    Q_INVOKABLE void raiseWindow(KWin::Window *window);
    Q_INVOKABLE QList<KWin::Window *> windowAt(const QPointF &point, int count = 1) const;

public Q_SLOTS:
    void slotWindowQuickTileLeft();
    void slotWindowQuickTileRight();
    void slotWindowQuickTileTop();
    void slotWindowQuickTileBottom();
    void slotWindowQuickTileTopLeft();
    void slotWindowQuickTileTopRight();
    void slotWindowQuickTileBottomLeft();
    void slotWindowQuickTileBottomRight();
    void slotSwitchDesktopNext();
    void slotSwitchDesktopPrevious();
    void slotSwitchDesktopRight();
    void slotSwitchDesktopLeft();
    void slotSwitchDesktopUp();
    void slotSwitchDesktopDown();
    void slotWindowToNextScreen();
    void slotWindowToPrevScreen();
    void slotWindowToRightScreen();
    void slotWindowToLeftScreen();
    void slotWindowToAboveScreen();
    void slotWindowToBelowScreen();
    void slotSwitchToNextScreen();
    void slotSwitchToPrevScreen();
    void slotSwitchToRightScreen();
    void slotSwitchToLeftScreen();
    void slotSwitchToAboveScreen();
    void slotSwitchToBelowScreen();
    void sendClientToScreen(KWin::Window *window, KWin::Output *output);
    void slotToggleShowDesktop();
    void slotWindowMaximize();
    void slotWindowMaximizeVertical();
    void slotWindowMaximizeHorizontal();
    void slotWindowMinimize();
    void slotWindowRaise();
    void slotWindowLower();
    void slotWindowRaiseOrLower();
    void slotActivateAttentionWindow();
    void slotWindowMoveLeft();
    void slotWindowMoveRight();
    void slotWindowMoveUp();
    void slotWindowMoveDown();
    void slotWindowExpandHorizontal();
    void slotWindowExpandVertical();
    void slotWindowShrinkHorizontal();
    void slotWindowShrinkVertical();
    void slotSwitchWindowUp();
    void slotSwitchWindowDown();
    void slotSwitchWindowRight();
    void slotSwitchWindowLeft();
    void slotIncreaseWindowOpacity();
    void slotLowerWindowOpacity();
    void slotWindowOperations();
    void slotWindowClose();
    void slotWindowMove();
    void slotWindowResize();
    void slotWindowAbove();
    void slotWindowBelow();
    void slotWindowOnAllDesktops();
    void slotWindowFullScreen();
    void slotWindowNoBorder();
    void slotWindowToNextDesktop();
    void slotWindowToPreviousDesktop();
    void slotWindowToDesktopRight();
    void slotWindowToDesktopLeft();
    void slotWindowToDesktopUp();
    void slotWindowToDesktopDown();

Q_SIGNALS:
    void stackingOrderChanged();
    void windowsChanged();
    void desktopsChanged();
    void currentDesktopChanged(KWin::VirtualDesktop *previous, KWin::Output *output);
    void windowAdded(KWin::Window *window);
    void windowRemoved(KWin::Window *window);
    void windowActivated(KWin::Window *window);
    void screensChanged();
    void screenOrderChanged();
    void cursorPosChanged();

protected:
    void connectNotify(const QMetaMethod &signal) override;

private:
    void run(const char *action);
    void quickTile(uint32_t side);
    QRectF area(ClientAreaOption option, const Output *output) const;

    Stage &m_stage;
    QPointer<KWin::VirtualDesktop> m_currentDesktop;
    QElapsedTimer m_lastTile;
    uint32_t m_lastSide = 0;
    QList<KWin::Output *> m_screenOrder;
};

void registerModule(Stage &stage);
}
