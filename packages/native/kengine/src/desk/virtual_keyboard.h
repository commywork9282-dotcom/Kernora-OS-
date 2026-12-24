// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KConfigWatcher>
#include <QObject>

namespace desk
{
class Desk;

class VirtualKeyboard final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.VirtualKeyboard")
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool visible READ visible NOTIFY visibleChanged)
    Q_PROPERTY(bool activeClientSupportsTextInput READ activeClientSupportsTextInput NOTIFY activeClientSupportsTextInputChanged)

public:
    explicit VirtualKeyboard(Desk &desk);

    bool available() const { return m_mask & 1; }
    bool enabled() const { return m_enabled; }
    bool active() const { return m_enabled && m_mask & 2; }
    bool visible() const { return m_mask & 4; }
    bool activeClientSupportsTextInput() const { return m_mask & 8; }
    void setEnabled(bool enabled);
    void setActive(bool active);

public Q_SLOTS:
    void forceActivate();
    bool willShowOnActive() const { return available() && m_enabled && m_mask & 16; }

Q_SIGNALS:
    void availableChanged();
    void enabledChanged();
    void activeChanged();
    void visibleChanged();
    void activeClientSupportsTextInputChanged();

private:
    void read();
    void state(uint32_t mask);
    Desk &m_desk;
    KConfigWatcher::Ptr m_watcher;
    uint32_t m_mask = 0;
    bool m_enabled = true;
};
}
