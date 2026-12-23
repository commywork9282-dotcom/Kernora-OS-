// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "workspace.h"

#include "scene.h"
#include "switcher.h"
#include "thumbnail.h"
#include "windowmodel.h"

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
}

Workspace::Workspace(Stage &stage)
    : m_stage(stage)
{
    desk::Desk &desk = stage.desk();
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

Output *Workspace::activeScreen() const
{
    return m_stage.activeOutput();
}

QList<VirtualDesktop *> Workspace::desktops() const
{
    return {m_stage.desktop()};
}

VirtualDesktop *Workspace::currentDesktop() const
{
    return m_stage.desktop();
}

void Workspace::setCurrentDesktop(VirtualDesktop *)
{
}

void Workspace::createDesktop(int, const QString &)
{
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
    case MovementArea:
    case MaximizeArea:
    case WorkArea:
        return m_stage.desk().roomOf(output->number());
    default:
        return output->geometry();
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
    return {1, 1};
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

void Workspace::removeDesktop(VirtualDesktop *)
{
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
    uint32_t edges = side;
    if (m_lastTile.isValid() && !m_lastTile.hasExpired(combineTime)) {
        if (bool(m_lastSide & sides) != bool(side & sides)) {
            edges |= m_lastSide;
        }
        m_lastTile.invalidate();
    } else {
        m_lastTile.start();
        m_lastSide = side;
    }
    if (!(edges & sides)) {
        edges |= sides;
    } else if (!(edges & ends)) {
        edges |= ends;
    }
    m_stage.desk().setTile(*window, edges);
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
    qmlRegisterType<Switcher>(module, 3, 0, "TabBoxSwitcher");
    qmlRegisterAnonymousType<Window>(module, 3);
    qmlRegisterAnonymousType<Output>(module, 3);
    qmlRegisterAnonymousType<VirtualDesktop>(module, 3);
    qmlRegisterAnonymousType<QAbstractItemModel>(module, 3);
}
}
