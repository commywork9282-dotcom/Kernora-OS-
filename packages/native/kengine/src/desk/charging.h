// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QVariantMap>

#include <optional>

namespace desk
{
class Desk;

class Charging final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.Charging")

public:
    static QString path();

    explicit Charging(Desk &desk);

public Q_SLOTS:
    Q_SCRIPTABLE void ripple();

private Q_SLOTS:
    void powerChanged(const QString &interface, const QVariantMap &changed, const QStringList &);

private:
    void power(bool onBattery);
    static QColor accent();

    Desk &m_desk;
    std::optional<bool> m_onBattery;
    QElapsedTimer m_last;
    int m_doubled = 0;
};
}
