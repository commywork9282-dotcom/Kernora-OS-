// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "keyboard_layouts.h"

#include "desk.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <utility>

#include <algorithm>

namespace desk
{
QDBusArgument &operator<<(QDBusArgument &argument, const LayoutNames &name)
{
    argument.beginStructure();
    argument << name.shortName << name.displayName << name.longName;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, LayoutNames &name)
{
    argument.beginStructure();
    argument >> name.shortName >> name.displayName >> name.longName;
    argument.endStructure();
    return argument;
}

KeyboardLayouts::KeyboardLayouts(Desk &desk)
    : m_desk(desk)
{
    qDBusRegisterMetaType<LayoutNames>();
    qDBusRegisterMetaType<QList<LayoutNames>>();
    connect(&desk, &Desk::keyboardLayoutsChanged, this, &KeyboardLayouts::updated);
    connect(&desk, &Desk::activeChanged, this, &KeyboardLayouts::windowChanged, Qt::QueuedConnection);
    connect(&desk, &Desk::windowRemoved, this, [this](KWin::Window *window) {
        if (m_policy == QStringLiteral("Win")) {
            m_groups.remove(QString::number(window->number()));
        }
    });
}

void KeyboardLayouts::publish(QDBusConnection &bus)
{
    if (!bus.registerObject(QStringLiteral("/Layouts"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
        || !bus.registerService(QStringLiteral("org.kde.keyboard"))) {
        qWarning("kdp-desk: could not publish keyboard layouts");
    }
}

uint KeyboardLayouts::getLayout() const
{
    return m_group;
}

bool KeyboardLayouts::setLayout(uint group)
{
    if (group >= static_cast<uint>(m_layouts.size())) {
        return false;
    }
    m_restoring = false;
    m_desk.selectKeyboardLayout(group);
    return true;
}

void KeyboardLayouts::switchToNextLayout()
{
    if (!m_layouts.empty()) {
        setLayout((m_group + 1) % m_layouts.size());
    }
}

void KeyboardLayouts::switchToPreviousLayout()
{
    if (!m_layouts.empty()) {
        setLayout((m_group + m_layouts.size() - 1) % m_layouts.size());
    }
}

QList<LayoutNames> KeyboardLayouts::getLayoutsList() const
{
    return m_layouts;
}

void KeyboardLayouts::updated(uint group, const QStringList &names)
{
    const KConfigGroup config(KSharedConfig::openConfig(QStringLiteral("kxkbrc")), QStringLiteral("Layout"));
    const bool configured = config.readEntry("Use", false);
    const auto codes = configured ? config.readEntry("LayoutList", QStringList{})
                                 : qEnvironmentVariable("XKB_DEFAULT_LAYOUT", "us").split(u',');
    const auto labels = configured ? config.readEntry("DisplayNames", QStringList{}) : QStringList{};
    m_policy = config.readEntry("SwitchMode", QStringLiteral("Global"));

    QList<LayoutNames> layouts;
    for (qsizetype i = 0; i < names.size(); ++i) {
        const QString code = codes.value(i);
        const QString label = labels.value(i);
        layouts.push_back({code, label.isEmpty() ? code : label, names[i]});
    }
    if (m_layouts != layouts) {
        m_layouts = std::move(layouts);
        m_groups.clear();
        Q_EMIT layoutListChanged();
    }
    const bool restored = std::exchange(m_restoring, false);
    if (!m_scope.isEmpty()) {
        m_groups.insert(m_scope, group);
    }
    if (std::exchange(m_group, group) == group) {
        return;
    }
    Q_EMIT layoutChanged(group);
    if (!restored) {
        auto osd = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/org/kde/osdService"),
                                                  QStringLiteral("org.kde.osdService"), QStringLiteral("kbdLayoutChanged"));
        osd << names.value(group);
        QDBusConnection::sessionBus().asyncCall(osd);
    }
}

void KeyboardLayouts::windowChanged()
{
    if (m_policy != QStringLiteral("Win") && m_policy != QStringLiteral("WinClass")) {
        return;
    }
    const auto stack = m_desk.stack();
    const auto entry = std::ranges::find_if(stack, [](const auto *window) { return window->isActive() && window->isNormalWindow(); });
    QString scope;
    if (entry != stack.end()) {
        scope = m_policy == QStringLiteral("Win") ? QString::number((*entry)->number()) : (*entry)->resourceClass();
    }
    if (m_scope == scope) {
        return;
    }
    m_scope = std::move(scope);
    const uint group = m_groups.value(m_scope);
    if (!m_scope.isEmpty() && group != m_group && group < static_cast<uint>(m_layouts.size())) {
        m_restoring = true;
        m_desk.selectKeyboardLayout(group);
    }
}
}
