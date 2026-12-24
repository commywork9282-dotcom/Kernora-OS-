// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KConfigWatcher>
#include <QObject>

#include <optional>

namespace desk
{
class TabletMode final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.TabletModeManager")
    Q_PROPERTY(bool tabletModeAvailable READ available NOTIFY tabletModeAvailableChanged)
    Q_PROPERTY(bool tabletMode READ active NOTIFY tabletModeChanged)

public:
    TabletMode();
    static QString path();
    bool available() const { return m_available; }
    bool active() const { return m_wanted.value_or(m_seen); }
    void see(bool available, bool on);

Q_SIGNALS:
    void tabletModeAvailableChanged(bool available);
    void tabletModeChanged(bool tabletMode);

private:
    void read();
    void set(bool seen, std::optional<bool> wanted);

    KConfigWatcher::Ptr m_watcher;
    bool m_available = false;
    bool m_seen = false;
    std::optional<bool> m_wanted;
};
}
