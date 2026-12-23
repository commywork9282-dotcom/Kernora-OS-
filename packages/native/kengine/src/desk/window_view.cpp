// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_view.h"

#include "desk.h"
#include "heap.h"
#include "screen_edges.h"

#include <KConfigGroup>

#include <QDBusConnection>
#include <QQmlComponent>
#include <QStandardPaths>

#include <algorithm>

namespace KWin
{
namespace
{
const QString service = QStringLiteral("org.kde.KWin.Effect.WindowView1");
const QString path = QStringLiteral("/org/kde/KWin/Effect/WindowView1");
constexpr int usualDuration = 300;
}

QString WindowView::file()
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kwin/effects/windowview/qml/main.qml"));
}

void WindowView::registerTypes(QQmlEngine &engine)
{
    static const bool once = [&engine] {
        registerHeap(engine);
        qmlRegisterUncreatableType<WindowView>("org.kde.KWin.Effect.WindowView", 1, 0, "WindowView", QStringLiteral("WindowView only tells its modes"));
        return true;
    }();
    Q_UNUSED(once)
}

WindowView::WindowView(QQmlEngine &engine, const QString &file)
    : FadingScene(engine, file)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(path, this, QDBusConnection::ExportScriptableSlots) || !bus.registerService(service)) {
        qWarning() << "kdp-desk: the name" << service << "is taken";
    }
}

WindowView::~WindowView()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterService(service);
    bus.unregisterObject(path);
}

bool WindowView::ignoreMinimized() const
{
    return m_ignoreMinimized;
}

WindowView::PresentWindowsMode WindowView::mode() const
{
    return m_mode;
}

qreal WindowView::partialActivationFactor() const
{
    return 0;
}

bool WindowView::gestureInProgress() const
{
    return false;
}

QList<QUuid> WindowView::selectedIds() const
{
    return m_selected;
}

void WindowView::reconfigure(const KConfigGroup &group, double pace)
{
    setAnimationDuration(static_cast<int>(usualDuration * pace));
    if (const bool ignore = group.readEntry("IgnoreMinimized", false); std::exchange(m_ignoreMinimized, ignore) != ignore) {
        Q_EMIT ignoreMinimizedChanged();
    }
    constexpr std::pair<const char *, PresentWindowsMode> borders[] = {
        {"BorderActivate", ModeCurrentDesktop},
        {"BorderActivateAll", ModeAllDesktops},
        {"BorderActivateClass", ModeWindowClass},
        {"BorderActivateClassCurrentDesktop", ModeWindowClassCurrentDesktop},
    };
    QList<desk::ScreenEdgeCallback> callbacks;
    for (const bool touch : {false, true}) {
        QList<uint32_t> taken;
        for (const auto &[key, mode] : borders) {
            for (const uint32_t border : desk::screenEdgeNumbers(group, touch ? QByteArray("Touch") + key : QByteArray(key), touch)) {
                if (!taken.contains(border)) {
                    taken.append(border);
                    callbacks.append({border, touch, [this, mode] {
                        toggle(mode);
                        return true;
                    }});
                }
            }
        }
    }
    Stage::get()->desk().setScreenEdgeCallbacks(*this, std::move(callbacks));
}

void WindowView::toggle(PresentWindowsMode mode)
{
    if (!isVisible()) {
        setMode(mode);
        select({});
        open();
    } else if (m_mode != mode) {
        setMode(mode);
    } else {
        deactivate(animationDuration());
    }
}

void WindowView::activate(const QStringList &handles)
{
    setMode(ModeWindowGroup);
    QList<QUuid> found;
    for (const QString &handle : handles) {
        const QUuid wanted(handle);
        const QList<Window *> all = Stage::get()->windows();
        if (std::ranges::find(all, wanted, &Window::internalId) != all.end()) {
            found.append(wanted);
        }
    }
    if (!found.isEmpty()) {
        select(found);
        open();
    }
}

void WindowView::open()
{
    m_searchText.clear();
    begin();
}

void WindowView::setMode(PresentWindowsMode mode)
{
    if (m_mode == mode) {
        return;
    }
    if (mode != ModeWindowGroup) {
        select({});
    }
    m_mode = mode;
    Q_EMIT modeChanged();
}

void WindowView::select(const QList<QUuid> &windows)
{
    if (m_selected != windows) {
        m_selected = windows;
        Q_EMIT selectedIdsChanged();
    }
}
}
