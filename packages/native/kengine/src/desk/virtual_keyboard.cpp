// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "virtual_keyboard.h"

#include "desk.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <utility>

namespace desk
{
VirtualKeyboard::VirtualKeyboard(Desk &desk)
    : m_desk(desk)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kwinrc"))))
{
    connect(&desk, &Desk::virtualKeyboardState, this, &VirtualKeyboard::state);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("Wayland")) {
            read();
        }
    });
    read();
    state(desk.virtualKeyboardMask());
}

void VirtualKeyboard::read()
{
    const KConfigGroup wayland(m_watcher->config(), QStringLiteral("Wayland"));
    const bool enabled = wayland.readEntry("VirtualKeyboardEnabled", true);
    if (std::exchange(m_enabled, enabled) != enabled) {
        Q_EMIT enabledChanged();
    }
}

void VirtualKeyboard::setEnabled(bool enabled)
{
    KConfigGroup wayland(m_watcher->config(), QStringLiteral("Wayland"));
    wayland.writeEntry("VirtualKeyboardEnabled", enabled, KConfig::Notify);
    wayland.sync();
    read();
}

void VirtualKeyboard::setActive(bool active)
{
    m_desk.showVirtualKeyboard(active);
}

void VirtualKeyboard::forceActivate()
{
    setActive(true);
}

void VirtualKeyboard::state(uint32_t mask)
{
    const auto changed = std::exchange(m_mask, mask) ^ mask;
    if (changed & 1) {
        Q_EMIT availableChanged();
    }
    if (changed & 2) {
        Q_EMIT activeChanged();
    }
    if (changed & 4) {
        Q_EMIT visibleChanged();
    }
    if (changed & 8) {
        Q_EMIT activeClientSupportsTextInputChanged();
    }
}
}
