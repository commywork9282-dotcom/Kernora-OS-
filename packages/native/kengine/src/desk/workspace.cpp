// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "workspace.h"

#include <utility>

namespace KWin
{
namespace
{
constexpr int combineTime = 1000;
constexpr uint32_t leftEdge = 1;
constexpr uint32_t topEdge = 2;
constexpr uint32_t rightEdge = 4;
constexpr uint32_t bottomEdge = 8;
constexpr uint32_t sides = leftEdge | rightEdge;
constexpr uint32_t ends = topEdge | bottomEdge;
}

Output::Output(uint32_t name, const desk::Screen &screen, QObject *parent)
    : QObject(parent)
    , m_name(name)
    , m_screen(screen)
{
}

uint32_t Output::name() const
{
    return m_name;
}

QRectF Output::geometry() const
{
    return m_screen.area;
}

qreal Output::devicePixelRatio() const
{
    return m_screen.scale;
}

QString VirtualDesktop::id() const
{
    return QStringLiteral("1");
}

Workspace::Workspace(desk::Desk &desk)
    : m_desk(desk)
    , m_desktop(new VirtualDesktop(this))
{
    connect(&desk, &desk::Desk::stackChanged, this, &Workspace::stackingOrderChanged);
    connect(&desk, &desk::Desk::windowAdded, this, &Workspace::windowAdded);
    connect(&desk, &desk::Desk::windowRemoved, this, &Workspace::windowRemoved);
    connect(&desk, &desk::Desk::activeChanged, this, [this] {
        Q_EMIT windowActivated(activeWindow());
    });
    connect(&desk, &desk::Desk::screensChanged, this, &Workspace::readScreens);
    readScreens();
}

QList<Window *> Workspace::stackingOrder() const
{
    return m_desk.stack();
}

Window *Workspace::activeWindow() const
{
    const QList<Window *> all = m_desk.stack();
    const auto active = std::ranges::find_if(all, &Window::isActive);
    return active == all.end() ? nullptr : *active;
}

void Workspace::setActiveWindow(Window *window)
{
    if (window && !window->isDeleted()) {
        m_desk.activate(*window);
    }
}

QList<Output *> Workspace::screens() const
{
    return m_screens;
}

Output *Workspace::activeScreen() const
{
    const Window *window = activeWindow();
    Output *found = window ? screenAt(window->frameGeometry().center()) : nullptr;
    return found || m_screens.isEmpty() ? found : m_screens.first();
}

VirtualDesktop *Workspace::currentDesktop() const
{
    return m_desktop;
}

void Workspace::readScreens()
{
    for (Output *gone : std::exchange(m_screens, {})) {
        gone->deleteLater();
    }
    for (const auto &[name, screen] : m_desk.screens()) {
        m_screens.append(new Output(name, screen, this));
    }
    Q_EMIT screensChanged();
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
        return m_desk.roomOf(output->name());
    default:
        return output->geometry();
    }
}

QRectF Workspace::clientArea(ClientAreaOption option, Window *window) const
{
    if (!window) {
        return {};
    }
    const Output *output = nullptr;
    qreal most = -1;
    for (const Output *screen : m_screens) {
        const QRectF shared = screen->geometry().intersected(window->frameGeometry());
        if (shared.width() * shared.height() > most) {
            most = shared.width() * shared.height();
            output = screen;
        }
    }
    return area(option, output);
}

QRectF Workspace::clientArea(ClientAreaOption option, Output *output, VirtualDesktop *) const
{
    return area(option, output);
}

Output *Workspace::screenAt(const QPointF &point) const
{
    Output *nearest = nullptr;
    qreal least = 0;
    for (Output *screen : m_screens) {
        const QRectF place = screen->geometry();
        const qreal away = std::hypot(point.x() - std::clamp(point.x(), place.left(), place.right()), point.y() - std::clamp(point.y(), place.top(), place.bottom()));
        if (!nearest || away < least) {
            nearest = screen;
            least = away;
        }
    }
    return nearest;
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
    m_desk.setTile(*window, edges);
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

void registerModule(desk::Desk &desk)
{
    constexpr const char *module = "org.kde.kwin";
    qmlRegisterSingletonType<Workspace>(module, 3, 0, "Workspace", [&desk](QQmlEngine *, QJSEngine *) {
        return new Workspace(desk);
    });
    qmlRegisterUncreatableType<Window>(module, 3, 0, "Window", QStringLiteral("made by the desk"));
    qmlRegisterUncreatableType<Output>(module, 3, 0, "Output", QStringLiteral("made by the desk"));
    qmlRegisterUncreatableType<VirtualDesktop>(module, 3, 0, "VirtualDesktop", QStringLiteral("made by the desk"));
}
}
