// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "workspace.h"
#include "screen_edges.h"

#include "scene.h"
#include "switcher.h"
#include "thumbnail.h"
#include "tilings.h"
#include "windowmodel.h"

#include <algorithm>
#include <utility>

namespace KWin
{
namespace
{
constexpr int combineTime = 1000;
constexpr uint32_t raiseCommand = 1;
constexpr uint32_t leftEdge = 1;
constexpr uint32_t topEdge = 2;
constexpr uint32_t rightEdge = 4;
constexpr uint32_t bottomEdge = 8;
constexpr uint32_t sides = leftEdge | rightEdge;
constexpr uint32_t ends = topEdge | bottomEdge;
std::function<void(const QByteArray &)> theRunner;
}

Workspace::Workspace(Stage &stage)
    : m_stage(stage)
{
    desk::Desk &desk = stage.desk();
    if (auto *desktops = desk.desktopManager()) {
        m_currentDesktop = currentDesktop();
        connect(desktops, &desk::Desktops::layoutChanged, this, &Workspace::desktopsChanged);
        connect(desktops, &desk::Desktops::currentChanged, this, [this] {
            auto *previous = m_currentDesktop.data();
            m_currentDesktop = currentDesktop();
            Q_EMIT currentDesktopChanged(previous, activeScreen());
        });
    }
    connect(&desk, &desk::Desk::stackChanged, this, &Workspace::stackingOrderChanged);
    connect(&desk, &desk::Desk::windowAdded, this, [this](Window *window) {
        Q_EMIT windowAdded(window);
        Q_EMIT windowsChanged();
    });
    connect(&desk, &desk::Desk::windowRemoved, this, [this](Window *window) {
        Q_EMIT windowRemoved(window);
        Q_EMIT windowsChanged();
    });
    connect(&desk, &desk::Desk::activeChanged, this, [this] {
        Q_EMIT windowActivated(activeWindow());
    });
    connect(&stage, &Stage::outputsChanged, this, &Workspace::screensChanged);
    m_screenOrder = screenOrder();
    connect(&stage, &Stage::outputsChanged, this, [this] {
        if (std::exchange(m_screenOrder, screenOrder()) != m_screenOrder) {
            Q_EMIT screenOrderChanged();
        }
    });
    connect(&desk, &desk::Desk::pointerFollowed, this, &Workspace::cursorPosChanged);
}

QList<Window *> Workspace::stackingOrder() const
{
    return m_stage.desk().stack();
}

QList<Window *> Workspace::windows() const
{
    return m_stage.windows();
}

QList<Window *> Workspace::windowList() const
{
    return m_stage.windows();
}

Window *Workspace::activeWindow() const
{
    return m_stage.activeWindow();
}

void Workspace::setActiveWindow(Window *window)
{
    if (window && !window->isDeleted()) {
        m_stage.activate(*window);
    }
}

QList<Output *> Workspace::screens() const
{
    return m_stage.outputs();
}

QList<Output *> Workspace::screenOrder() const
{
    QList<Output *> order = m_stage.outputs();
    std::ranges::stable_sort(order, {}, &Output::rank);
    return order;
}

void Workspace::connectNotify(const QMetaMethod &signal)
{
    if (signal == QMetaMethod::fromSignal(&Workspace::cursorPosChanged)) {
        m_stage.desk().followPointer();
    }
}

QPoint Workspace::cursorPos() const
{
    m_stage.desk().followPointer();
    return m_stage.desk().pointer().toPoint();
}

Output *Workspace::activeScreen() const
{
    return m_stage.activeOutput();
}

QList<VirtualDesktop *> Workspace::desktops() const
{
    const auto *manager = m_stage.desk().desktopManager();
    return manager ? manager->desktopItems() : QList<VirtualDesktop *>();
}

VirtualDesktop *Workspace::currentDesktop() const
{
    const auto *manager = m_stage.desk().desktopManager();
    return manager ? manager->desktopItem(manager->current()) : nullptr;
}

void Workspace::setCurrentDesktop(VirtualDesktop *desktop)
{
    if (auto *manager = m_stage.desk().desktopManager(); manager && desktop) {
        manager->setCurrent(desktop->id());
    }
}

void Workspace::createDesktop(int position, const QString &name)
{
    if (auto *manager = m_stage.desk().desktopManager()) {
        manager->createDesktop(static_cast<uint>(std::max(0, position)), name);
    }
}

TileManager *Workspace::tilingForScreen(const QString &connector) const
{
    return tilingForScreen(m_stage.output(connector));
}

TileManager *Workspace::tilingForScreen(Output *output) const
{
    const desk::Tilings *tilings = desk::Tilings::get();
    return tilings ? tilings->of(output) : nullptr;
}

QStringList Workspace::activities() const
{
    return {currentActivity()};
}

QString Workspace::currentActivity() const
{
    return QStringLiteral("00000000-0000-0000-0000-000000000000");
}

QRectF Workspace::area(ClientAreaOption option, const Output *output) const
{
    if (!output) {
        return {};
    }
    switch (option) {
    case PlacementArea:
    case MaximizeArea:
        return m_stage.desk().roomOf(output->number());
    case WorkArea: {
        QRectF whole;
        for (const Output *each : m_stage.outputs()) {
            whole |= m_stage.desk().roomOf(each->number());
        }
        return whole.toAlignedRect();
    }
    case FullArea:
        return virtualScreenGeometry();
    default:
        return output->exact();
    }
}

QRectF Workspace::clientArea(ClientAreaOption option, Window *window) const
{
    if (!window) {
        return {};
    }
    return area(option, window->output());
}

QRectF Workspace::clientArea(ClientAreaOption option, Output *output, VirtualDesktop *) const
{
    return area(option, output);
}

Output *Workspace::screenAt(const QPointF &point) const
{
    return m_stage.outputAt(point);
}

QSize Workspace::desktopGridSize() const
{
    const auto *manager = m_stage.desk().desktopManager();
    return manager ? manager->grid() : QSize(1, 1);
}

int Workspace::desktopGridWidth() const
{
    return desktopGridSize().width();
}

int Workspace::desktopGridHeight() const
{
    return desktopGridSize().height();
}

QRect Workspace::virtualScreenGeometry() const
{
    QRectF whole;
    for (const Output *output : m_stage.outputs()) {
        whole |= output->geometry();
    }
    return whole.toAlignedRect();
}

QSize Workspace::workspaceSize() const
{
    return virtualScreenGeometry().size();
}

int Workspace::workspaceWidth() const
{
    return workspaceSize().width();
}

int Workspace::workspaceHeight() const
{
    return workspaceSize().height();
}

void Workspace::removeDesktop(VirtualDesktop *desktop)
{
    if (auto *manager = m_stage.desk().desktopManager(); manager && desktop) {
        manager->removeDesktop(desktop->id());
    }
}

void Workspace::raiseWindow(Window *window)
{
    if (window && !window->isDeleted()) {
        kdp::desk::shortcut_window_command(m_stage.desk().channel(), m_stage.desk().id(), window->number(), raiseCommand);
        m_stage.desk().flushLater();
    }
}

QList<Window *> Workspace::windowAt(const QPointF &point, int count) const
{
    QList<Window *> found;
    const QList<Window *> stack = m_stage.desk().stack();
    for (auto each = stack.crbegin(); each != stack.crend() && (count < 0 || found.size() < count); ++each) {
        if (!(*each)->isDeleted() && !(*each)->isMinimized() && (*each)->seen() && (*each)->frameGeometry().contains(point)) {
            found.append(*each);
        }
    }
    return found;
}

void Workspace::quickTile(uint32_t side)
{
    const Window *window = activeWindow();
    if (!window) {
        return;
    }
    uint32_t wanted = side;
    if (m_lastTile.isValid() && !m_lastTile.hasExpired(combineTime)) {
        const auto turned = [this, side](uint32_t some, uint32_t other) {
            return (m_lastSide & ~some) == 0 && (side & ~other) == 0;
        };
        if (turned(sides, ends) || turned(ends, sides)) {
            wanted |= m_lastSide;
        }
        m_lastTile.invalidate();
    } else {
        m_lastTile.start();
        m_lastSide = side;
    }
    m_stage.desk().pushTile(*window, wanted);
}

void Workspace::slotWindowQuickTileLeft()
{
    quickTile(leftEdge);
}

void Workspace::slotWindowQuickTileRight()
{
    quickTile(rightEdge);
}

void Workspace::slotWindowQuickTileTop()
{
    quickTile(topEdge);
}

void Workspace::slotWindowQuickTileBottom()
{
    quickTile(bottomEdge);
}

void Workspace::slotWindowQuickTileTopLeft()
{
    quickTile(topEdge | leftEdge);
}

void Workspace::slotWindowQuickTileTopRight()
{
    quickTile(topEdge | rightEdge);
}

void Workspace::slotWindowQuickTileBottomLeft()
{
    quickTile(bottomEdge | leftEdge);
}

void Workspace::slotWindowQuickTileBottomRight()
{
    quickTile(bottomEdge | rightEdge);
}

void Workspace::setRunner(std::function<void(const QByteArray &)> runner)
{
    theRunner = std::move(runner);
}

void Workspace::run(const char *action)
{
    if (theRunner) {
        theRunner(QByteArray(action));
    }
}

void Workspace::slotSwitchDesktopNext()
{
    run("Switch to Next Desktop");
}

void Workspace::slotSwitchDesktopPrevious()
{
    run("Switch to Previous Desktop");
}

void Workspace::slotSwitchDesktopRight()
{
    run("Switch One Desktop to the Right");
}

void Workspace::slotSwitchDesktopLeft()
{
    run("Switch One Desktop to the Left");
}

void Workspace::slotSwitchDesktopUp()
{
    run("Switch One Desktop Up");
}

void Workspace::slotSwitchDesktopDown()
{
    run("Switch One Desktop Down");
}

void Workspace::slotWindowToNextScreen()
{
    run("Window to Next Screen");
}

void Workspace::slotWindowToPrevScreen()
{
    run("Window to Previous Screen");
}

void Workspace::slotWindowToRightScreen()
{
    run("Window One Screen to the Right");
}

void Workspace::slotWindowToLeftScreen()
{
    run("Window One Screen to the Left");
}

void Workspace::slotWindowToAboveScreen()
{
    run("Window One Screen Up");
}

void Workspace::slotWindowToBelowScreen()
{
    run("Window One Screen Down");
}

void Workspace::slotSwitchToNextScreen()
{
    run("Switch to Next Screen");
}

void Workspace::slotSwitchToPrevScreen()
{
    run("Switch to Previous Screen");
}

void Workspace::slotSwitchToRightScreen()
{
    run("Switch to Screen to the Right");
}

void Workspace::slotSwitchToLeftScreen()
{
    run("Switch to Screen to the Left");
}

void Workspace::slotSwitchToAboveScreen()
{
    run("Switch to Screen Above");
}

void Workspace::slotSwitchToBelowScreen()
{
    run("Switch to Screen Below");
}

void Workspace::sendClientToScreen(Window *window, Output *output)
{
    if (window && output) {
        m_stage.send(*window, *output);
    }
}

void Workspace::slotToggleShowDesktop()
{
    run("Show Desktop");
}

void Workspace::slotWindowMaximizeVertical()
{
    run("Window Maximize Vertical");
}

void Workspace::slotWindowMaximizeHorizontal()
{
    run("Window Maximize Horizontal");
}

void Workspace::slotWindowMaximize()
{
    run("Window Maximize");
}

void Workspace::slotWindowMinimize()
{
    run("Window Minimize");
}

void Workspace::slotWindowRaise()
{
    run("Window Raise");
}

void Workspace::slotWindowLower()
{
    run("Window Lower");
}

void Workspace::slotWindowRaiseOrLower()
{
    run("Toggle Window Raise/Lower");
}

void Workspace::slotActivateAttentionWindow()
{
    run("Activate Window Demanding Attention");
}

void Workspace::slotWindowMoveLeft()
{
    run("Window Pack Left");
}

void Workspace::slotWindowMoveRight()
{
    run("Window Pack Right");
}

void Workspace::slotWindowMoveUp()
{
    run("Window Pack Up");
}

void Workspace::slotWindowMoveDown()
{
    run("Window Pack Down");
}

void Workspace::slotWindowExpandHorizontal()
{
    run("Window Grow Horizontal");
}

void Workspace::slotWindowExpandVertical()
{
    run("Window Grow Vertical");
}

void Workspace::slotWindowShrinkHorizontal()
{
    run("Window Shrink Horizontal");
}

void Workspace::slotWindowShrinkVertical()
{
    run("Window Shrink Vertical");
}

void Workspace::slotSwitchWindowUp()
{
    run("Switch Window Up");
}

void Workspace::slotSwitchWindowDown()
{
    run("Switch Window Down");
}

void Workspace::slotSwitchWindowRight()
{
    run("Switch Window Right");
}

void Workspace::slotSwitchWindowLeft()
{
    run("Switch Window Left");
}

void Workspace::slotIncreaseWindowOpacity()
{
    run("Increase Opacity");
}

void Workspace::slotLowerWindowOpacity()
{
    run("Decrease Opacity");
}

void Workspace::slotWindowOperations()
{
    run("Window Operations Menu");
}

void Workspace::slotWindowClose()
{
    run("Window Close");
}

void Workspace::slotWindowMove()
{
    run("Window Move");
}

void Workspace::slotWindowResize()
{
    run("Window Resize");
}

void Workspace::slotWindowAbove()
{
    run("Window Above Other Windows");
}

void Workspace::slotWindowBelow()
{
    run("Window Below Other Windows");
}

void Workspace::slotWindowOnAllDesktops()
{
    run("Window On All Desktops");
}

void Workspace::slotWindowFullScreen()
{
    run("Window Fullscreen");
}

void Workspace::slotWindowNoBorder()
{
    run("Window No Border");
}

void Workspace::slotWindowToNextDesktop()
{
    run("Window to Next Desktop");
}

void Workspace::slotWindowToPreviousDesktop()
{
    run("Window to Previous Desktop");
}

void Workspace::slotWindowToDesktopRight()
{
    run("Window One Desktop to the Right");
}

void Workspace::slotWindowToDesktopLeft()
{
    run("Window One Desktop to the Left");
}

void Workspace::slotWindowToDesktopUp()
{
    run("Window One Desktop Up");
}

void Workspace::slotWindowToDesktopDown()
{
    run("Window One Desktop Down");
}

void registerModule(Stage &stage)
{
    constexpr const char *module = "org.kde.kwin";
    qmlRegisterSingletonType<Workspace>(module, 3, 0, "Workspace", [&stage](QQmlEngine *, QJSEngine *) {
        return new Workspace(stage);
    });
    qmlRegisterType<WindowThumbnail>(module, 3, 0, "WindowThumbnail");
    qmlRegisterType<DesktopBackground>(module, 3, 0, "DesktopBackground");
    qmlRegisterType<WindowModel>(module, 3, 0, "WindowModel");
    qmlRegisterType<WindowFilterModel>(module, 3, 0, "WindowFilterModel");
    qmlRegisterType<ShortcutHandler>(module, 3, 0, "ShortcutHandler");
    qmlRegisterUncreatableType<SceneView>(module, 3, 0, "SceneView", QStringLiteral("SceneView only tells about the screen"));
    qmlRegisterType<SceneEffect>(module, 3, 0, "SceneEffect");
    qmlRegisterUncreatableType<Tile>(module, 3, 0, "Tile", QStringLiteral("tiles are made by splitting others"));
    qmlRegisterUncreatableType<Tile>(module, 3, 0, "CustomTile", QStringLiteral("tiles are made by splitting others"));
    qmlRegisterAnonymousType<TileManager>(module, 3);
    qmlRegisterType<Switcher>(module, 3, 0, "TabBoxSwitcher");
    qmlRegisterAnonymousType<Window>(module, 3);
    qmlRegisterAnonymousType<Output>(module, 3);
    qmlRegisterAnonymousType<VirtualDesktop>(module, 3);
    qmlRegisterAnonymousType<QAbstractItemModel>(module, 3);
    qmlRegisterType<ScreenEdgeHandler>(module, 3, 0, "ScreenEdgeHandler");
}
}
