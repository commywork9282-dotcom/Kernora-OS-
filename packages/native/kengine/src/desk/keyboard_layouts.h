// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

class QDBusArgument;
class QDBusConnection;

namespace desk
{
class Desk;

struct LayoutNames {
    QString shortName;
    QString displayName;
    QString longName;
    bool operator==(const LayoutNames &) const = default;
};

QDBusArgument &operator<<(QDBusArgument &argument, const LayoutNames &name);
const QDBusArgument &operator>>(const QDBusArgument &argument, LayoutNames &name);

class KeyboardLayouts final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KeyboardLayouts")

public:
    explicit KeyboardLayouts(Desk &desk);
    void publish(QDBusConnection &bus);

public Q_SLOTS:
    uint getLayout() const;
    bool setLayout(uint group);
    void switchToNextLayout();
    void switchToPreviousLayout();
    QList<desk::LayoutNames> getLayoutsList() const;

Q_SIGNALS:
    void layoutChanged(uint group);
    void layoutListChanged();

private:
    void updated(uint group, const QStringList &names);
    void windowChanged();

    Desk &m_desk;
    QList<LayoutNames> m_layouts;
    QHash<QString, uint> m_groups;
    QString m_policy;
    QString m_scope;
    uint m_group = 0;
    bool m_restoring = false;
};
}

Q_DECLARE_METATYPE(desk::LayoutNames)
