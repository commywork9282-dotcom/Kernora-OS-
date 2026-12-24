// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QStringList>

namespace desk
{
class Compositing final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Compositing")
    Q_PROPERTY(bool active READ yes CONSTANT)
    Q_PROPERTY(bool compositingPossible READ yes CONSTANT)
    Q_PROPERTY(QString compositingNotPossibleReason READ nothing CONSTANT)
    Q_PROPERTY(bool openGLIsBroken READ no CONSTANT)
    Q_PROPERTY(QString compositingType READ type CONSTANT)
    Q_PROPERTY(QStringList supportedOpenGLPlatformInterfaces READ interfaces CONSTANT)
    Q_PROPERTY(bool platformRequiresCompositing READ yes CONSTANT)

public:
    static QString path() { return QStringLiteral("/Compositor"); }

    bool yes() const { return true; }
    bool no() const { return false; }
    QString nothing() const { return {}; }
    QString type() const { return QStringLiteral("gl2"); }
    QStringList interfaces() const { return {QStringLiteral("egl")}; }

Q_SIGNALS:
    void compositingToggled(bool active);
};
}
