// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "lockscreenservice.h"

#include <QDBusConnection>
#include <QDateTime>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>

#include <KConfig>
#include <KConfigGroup>

LockScreenService::LockScreenService()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/LockScreen"), this, QDBusConnection::ExportAllSlots);
    bus.registerService(QStringLiteral("org.kernora.LockScreen"));
}

void LockScreenService::SetNotifications(const QString &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (document.isArray() && json.size() < 512 * 1024) {
        m_notifications = json;
    }
}

QString LockScreenService::Notifications() const
{
    return m_notifications;
}

bool LockScreenService::IsActive(const QString &name)
{
    if (name == QLatin1String("dnd")) {
        return doNotDisturb();
    }
    if (name == QLatin1String("mute")) {
        return muted();
    }
    return false;
}

bool LockScreenService::Toggle(const QString &name)
{
    if (name == QLatin1String("dnd")) {
        setDoNotDisturb(!doNotDisturb());
        return doNotDisturb();
    }
    if (name == QLatin1String("mute")) {
        setMuted(!muted());
        return muted();
    }
    return false;
}

bool LockScreenService::doNotDisturb()
{
    KConfig config(QStringLiteral("plasmanotifyrc"));
    const QDateTime until = config.group(QStringLiteral("DoNotDisturb")).readEntry("Until", QDateTime());
    return until.isValid() && until > QDateTime::currentDateTime();
}

void LockScreenService::setDoNotDisturb(bool on)
{
    KConfig config(QStringLiteral("plasmanotifyrc"));
    KConfigGroup group = config.group(QStringLiteral("DoNotDisturb"));
    if (on) {
        group.writeEntry("Until", QDateTime::currentDateTime().addYears(1), KConfig::Notify);
    } else {
        group.deleteEntry("Until", KConfig::Notify);
    }
    config.sync();
}

static QString audioTool()
{
    return QStandardPaths::findExecutable(QStringLiteral("wpctl"));
}

bool LockScreenService::muted()
{
    const QString tool = audioTool();
    if (tool.isEmpty()) {
        return false;
    }
    QProcess process;
    process.start(tool, {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@")});
    process.waitForFinished(2000);
    return QString::fromUtf8(process.readAllStandardOutput()).contains(QLatin1String("[MUTED]"));
}

void LockScreenService::setMuted(bool on)
{
    const QString tool = audioTool();
    if (tool.isEmpty()) {
        return;
    }
    QProcess::execute(tool, {QStringLiteral("set-mute"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), on ? QStringLiteral("1") : QStringLiteral("0")});
}
