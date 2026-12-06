// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appname.h"

#include <QQmlEngine>
#include <QQmlExtensionPlugin>

namespace Kernora
{

class AppNames : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    Q_INVOKABLE QString name(const QString &resourceName, const QString &resourceClass, const QString &desktopFile, const QString &caption) const
    {
        return appName(resourceName + QLatin1Char(' ') + resourceClass, desktopFile, caption);
    }
};

class WindowsPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    void registerTypes(const char *uri) override
    {
        qmlRegisterSingletonType<AppNames>(uri, 1, 0, "AppNames", [](QQmlEngine *, QJSEngine *) -> QObject * {
            return new AppNames;
        });
    }
};

}

#include "windowsplugin.moc"
