// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tablet_mode.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <utility>

namespace desk
{
TabletMode::TabletMode()
    : m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kwinrc"))))
{
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("Input")) {
            read();
        }
    });
    read();
}

QString TabletMode::path()
{
    return QStringLiteral("/org/kde/KWin");
}

void TabletMode::see(bool available, bool on)
{
    if (std::exchange(m_available, available) != available) {
        Q_EMIT tabletModeAvailableChanged(available);
    }
    set(on, m_wanted);
}

void TabletMode::read()
{
    const QString mode = KConfigGroup(m_watcher->config(), QStringLiteral("Input")).readEntry("TabletMode", QStringLiteral("auto"));
    set(m_seen, mode == QLatin1String("on") ? std::optional(true) : mode == QLatin1String("off") ? std::optional(false) : std::nullopt);
}

void TabletMode::set(bool seen, std::optional<bool> wanted)
{
    const bool before = active();
    m_seen = seen;
    m_wanted = wanted;
    if (active() != before) {
        Q_EMIT tabletModeChanged(active());
    }
}
}
