// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "charging.h"

#include "desk.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QStandardPaths>

#include <algorithm>

namespace desk
{
namespace
{
constexpr int mostDoubled = 3;
constexpr qint64 quietTime = 2000;
const QString upower = QStringLiteral("org.freedesktop.UPower");
const QString upowerPath = QStringLiteral("/org/freedesktop/UPower");
const QString properties = QStringLiteral("org.freedesktop.DBus.Properties");
}

QString Charging::path()
{
    return QStringLiteral("/org/kernora/Charging");
}

Charging::Charging(Desk &desk)
    : m_desk(desk)
{
    QDBusConnection system = QDBusConnection::systemBus();
    system.connect(upower, upowerPath, properties, QStringLiteral("PropertiesChanged"), this, SLOT(powerChanged(QString, QVariantMap, QStringList)));
    QDBusMessage call = QDBusMessage::createMethodCall(upower, upowerPath, properties, QStringLiteral("Get"));
    call << upower << QStringLiteral("OnBattery");
    auto *watcher = new QDBusPendingCallWatcher(system.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *done) {
        const QDBusPendingReply<QDBusVariant> reply = *done;
        if (!reply.isError() && !m_onBattery) {
            m_onBattery = reply.value().variant().toBool();
        }
        done->deleteLater();
    });
}

void Charging::powerChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    const auto found = changed.constFind(QStringLiteral("OnBattery"));
    if (interface == upower && found != changed.constEnd()) {
        power(found->toBool());
    }
}

void Charging::power(bool onBattery)
{
    if (m_onBattery.value_or(false) && !onBattery) {
        if (!m_last.isValid() || m_last.elapsed() > quietTime << m_doubled) {
            ripple();
            m_doubled = 0;
        } else {
            m_doubled = std::min(mostDoubled, m_doubled + 1);
        }
        m_last.start();
    }
    m_onBattery = onBattery;
}

void Charging::ripple()
{
    const QColor color = accent();
    kdp::desk::ripple(m_desk.channel(), m_desk.id(), color.redF(), color.greenF(), color.blueF());
    m_desk.display().flush();
}

QColor Charging::accent()
{
    const KSharedConfig::Ptr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->reparseConfiguration();
    const KConfigGroup window = globals->group(QStringLiteral("Colors:Window"));
    const QString scheme = globals->group(QStringLiteral("General")).readEntry("ColorScheme", QString());
    const bool named = scheme.startsWith(QLatin1String("Kernora")) && (scheme.endsWith(QLatin1String("Dark")) || scheme.endsWith(QLatin1String("Light")));
    const bool dark = named ? scheme.endsWith(QLatin1String("Dark")) : window.readEntry("BackgroundNormal", QColor(Qt::black)).lightnessF() < 0.5f;

    const KConfig kernora(QStringLiteral("kernorarc"));
    const KConfigGroup style(&kernora, QStringLiteral("Style"));
    QString group = style.readEntry("generation", QStringLiteral("md3"));
    if (group != QLatin1String("md1") && group != QLatin1String("md2")) {
        group = QStringLiteral("md3");
        const QString contrast = style.readEntry("contrast", QStringLiteral("standard"));
        if (contrast == QLatin1String("medium") || contrast == QLatin1String("high")) {
            group += QLatin1Char('-') + contrast;
        }
    }
    group += dark ? QLatin1String("-dark") : QLatin1String("-light");
    for (const QString &name : {style.readEntry("colour", QStringLiteral("kernora")), QStringLiteral("kernora")}) {
        const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/palettes/%1.conf").arg(name));
        if (file.isEmpty()) {
            continue;
        }
        const KConfig palette(file, KConfig::SimpleConfig);
        const QColor tone(QLatin1Char('#') + palette.group(group).readEntry(dark ? "accent1_100" : "accent1_600", QString()));
        if (tone.isValid()) {
            return tone;
        }
    }
    return window.readEntry("DecorationFocus", QColor(0x3d, 0xae, 0xe9));
}
}
