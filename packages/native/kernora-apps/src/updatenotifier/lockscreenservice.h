// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QString>

class LockScreenService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.LockScreen")

public:
    LockScreenService();

public Q_SLOTS:
    bool IsActive(const QString &name);
    bool Toggle(const QString &name);
    void SetNotifications(const QString &json);
    QString Notifications() const;

private:
    static bool doNotDisturb();
    static void setDoNotDisturb(bool on);
    static bool muted();
    static void setMuted(bool on);

    QString m_notifications = QStringLiteral("[]");
};
