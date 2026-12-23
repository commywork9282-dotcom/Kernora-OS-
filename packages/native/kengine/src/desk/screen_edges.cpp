// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen_edges.h"

#include "desk.h"
#include "stage.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QPointer>

#include <algorithm>
#include <utility>

namespace desk
{
namespace
{
enum Action {
    None,
    ShowDesktop,
    LockScreen,
    KRunner,
    ActivityManager,
    ApplicationLauncher,
};

constexpr const char *borders[] = {"Top", "TopRight", "Right", "BottomRight", "Bottom", "BottomLeft", "Left", "TopLeft"};
constexpr const char *actions[] = {"None", "ShowDesktop", "LockScreen", "KRunner", "ActivityManager", "ApplicationLauncher"};
constexpr qsizetype callbackLimit = 2048;

bool validBorder(uint32_t border, bool touch)
{
    return border < std::size(borders) && (!touch || border % 2 == 0);
}

void call(const char *service, const char *path, const char *interface, const char *method)
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        QString::fromLatin1(service), QString::fromLatin1(path), QString::fromLatin1(interface), QString::fromLatin1(method)));
}
}

QList<uint32_t> screenEdgeNumbers(const KConfigGroup &group, const QByteArray &key, bool touch)
{
    QList<uint32_t> numbers;
    for (const QString &value : group.readEntry(key.constData(), QStringList())) {
        bool valid = false;
        const uint32_t border = value.toUInt(&valid);
        if (valid && validBorder(border, touch) && !numbers.contains(border)) {
            numbers.append(border);
        }
    }
    return numbers;
}

void Desk::reloadScreenEdges()
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    config->reparseConfiguration();
    for (bool touch : {false, true}) {
        const auto group = config->group(touch ? QStringLiteral("TouchEdges") : QStringLiteral("ElectricBorders"));
        for (uint32_t border = 0; border < std::size(borders); ++border) {
            const QString value = group.readEntry(borders[border], QString());
            const auto action = std::ranges::find_if(actions, [&](const char *name) {
                return value.compare(QLatin1String(name), Qt::CaseInsensitive) == 0;
            });
            m_edgeActions[touch][border] = validBorder(border, touch) && action != std::end(actions)
                ? static_cast<unsigned>(action - std::begin(actions)) : unsigned{None};
        }
    }
    m_edgesOnFullscreen = config->group(QStringLiteral("ScreenEdges")).readEntry("RemainActiveOnFullscreen", false);
    const int grid = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::GeneralFont)).boundingRect(QLatin1Char('M')).height();
    m_cornerOffset = static_cast<uint32_t>(std::clamp(4 * grid, 0, 256));
    publishScreenEdges();
}

bool Desk::addScreenEdgeCallback(QObject &owner, ScreenEdgeCallback callback)
{
    if (!validBorder(callback.border, callback.touch) || m_edgeCallbacks.size() >= callbackLimit) {
        return false;
    }
    if (callback.touch && std::ranges::any_of(m_edgeCallbacks, [&](const ReservedEdge &entry) {
            return entry.owner == &owner && entry.callback.touch && entry.callback.border == callback.border;
        })) {
        return false;
    }
    connect(&owner, &QObject::destroyed, this, &Desk::removeScreenEdgeCallbacks, Qt::UniqueConnection);
    m_edgeCallbacks.append({&owner, std::move(callback)});
    publishScreenEdges();
    return true;
}

bool Desk::removeScreenEdgeCallback(QObject &owner, uint32_t border, bool touch)
{
    const auto removed = m_edgeCallbacks.removeIf([&](const ReservedEdge &entry) {
        return entry.owner == &owner && entry.callback.border == border && entry.callback.touch == touch;
    });
    publishScreenEdges();
    return removed != 0;
}

void Desk::setScreenEdgeCallbacks(QObject &owner, QList<ScreenEdgeCallback> callbacks)
{
    m_edgeCallbacks.removeIf([&](const ReservedEdge &entry) { return entry.owner == &owner; });
    if (!callbacks.isEmpty()) {
        connect(&owner, &QObject::destroyed, this, &Desk::removeScreenEdgeCallbacks, Qt::UniqueConnection);
    }
    for (auto &callback : callbacks) {
        if (m_edgeCallbacks.size() >= callbackLimit) {
            break;
        }
        if (validBorder(callback.border, callback.touch)) {
            m_edgeCallbacks.append({&owner, std::move(callback)});
        }
    }
    publishScreenEdges();
}

void Desk::removeScreenEdgeCallbacks(QObject *owner)
{
    m_edgeCallbacks.removeIf([owner](const ReservedEdge &entry) { return entry.owner == owner; });
    publishScreenEdges();
}

void Desk::publishScreenEdges()
{
    std::array<uint32_t, 5> settings{0, 0, 0, m_edgesOnFullscreen, m_cornerOffset};
    for (bool touch : {false, true}) {
        for (uint32_t border = 0; border < std::size(borders); ++border) {
            const unsigned action = m_edgeActions[touch][border];
            if (action != None) {
                settings[touch] |= 1u << border;
            }
            if (!touch && (action == ShowDesktop || action == ApplicationLauncher)) {
                settings[2] |= 1u << border;
            }
        }
    }
    for (const auto &entry : m_edgeCallbacks) {
        const uint32_t bit = 1u << entry.callback.border;
        settings[entry.callback.touch] |= bit;
        if (!entry.callback.touch && m_edgeActions[0][entry.callback.border] == None) {
            settings[2] |= bit;
        }
    }
    if (std::exchange(m_edgeSettings, settings) != settings) {
        kdp::desk::set_screen_edges(channel(), id(), settings[0], settings[1], settings[2], settings[3], settings[4]);
        flushLater();
    }
}

void Desk::screen_edge(uint32_t border, uint32_t touch)
{
    if (touch > 1 || !validBorder(border, touch)) {
        return;
    }
    switch (m_edgeActions[touch][border]) {
    case ShowDesktop:
        setDesktopShown(!desktopShown());
        break;
    case LockScreen:
        call("org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "Lock");
        break;
    case KRunner:
        call("org.kde.krunner", "/App", "org.kde.krunner.App", "display");
        break;
    case ActivityManager:
        call("org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "toggleActivityManager");
        break;
    case ApplicationLauncher:
        call("org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "activateLauncherMenu");
        break;
    default:
        break;
    }
    if (!touch && m_edgeActions[touch][border] != None) {
        return;
    }

    QList<std::pair<QPointer<QObject>, std::function<bool()>>> callbacks;
    for (const auto &entry : m_edgeCallbacks) {
        if (entry.callback.border == border && entry.callback.touch == static_cast<bool>(touch)) {
            callbacks.append({entry.owner, entry.callback.run});
        }
    }
    QObject *handled = nullptr;
    for (const auto &[owner, run] : callbacks) {
        if (owner && (!handled || handled == owner) && run()) {
            if (touch) {
                return;
            }
            handled = owner;
        }
    }
}
}

namespace KWin
{
void ScreenEdgeHandler::setEnabled(bool enabled)
{
    if (std::exchange(m_enabled, enabled) != enabled) {
        reserve();
        Q_EMIT enabledChanged();
    }
}

void ScreenEdgeHandler::setEdge(Edge edge)
{
    if (std::exchange(m_edge, edge) != edge) {
        reserve();
        Q_EMIT edgeChanged();
    }
}

void ScreenEdgeHandler::setMode(Mode mode)
{
    if (std::exchange(m_mode, mode) != mode) {
        reserve();
        Q_EMIT modeChanged();
    }
}

void ScreenEdgeHandler::reserve()
{
    if (Stage *stage = Stage::get()) {
        QList<desk::ScreenEdgeCallback> callbacks;
        if (m_enabled && m_edge >= TopEdge && m_edge < EDGE_COUNT) {
            callbacks.append({static_cast<uint32_t>(m_edge), m_mode == Mode::Touch, [this] {
                Q_EMIT activated();
                return true;
            }});
        }
        stage->desk().setScreenEdgeCallbacks(*this, std::move(callbacks));
    }
}
}
