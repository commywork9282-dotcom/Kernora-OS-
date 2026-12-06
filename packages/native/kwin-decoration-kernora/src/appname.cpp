// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appname.h"

#include <KConfigGroup>
#include <KDesktopFile>

#include <QDirIterator>
#include <QHash>
#include <QStandardPaths>

#include <algorithm>

namespace Kernora
{

namespace
{

QString desktopName(const QString &path)
{
    if (path.isEmpty()) {
        return QString();
    }
    KDesktopFile file(path);
    if (file.noDisplay() && file.readName().isEmpty()) {
        return QString();
    }
    return file.readName();
}

QString idName(const QString &id)
{
    if (id.isEmpty()) {
        return QString();
    }
    QString hidden;
    const QStringList paths = QStandardPaths::locateAll(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop"));
    for (const QString &path : paths) {
        KDesktopFile file(path);
        const QString name = file.readName();
        if (name.isEmpty()) {
            continue;
        }
        if (!file.noDisplay()) {
            return name;
        }
        if (hidden.isEmpty()) {
            hidden = name;
        }
    }
    return hidden;
}

const QHash<QString, QString> &startupClasses()
{
    static QHash<QString, QString> classes;
    static bool scanned = false;
    if (scanned) {
        return classes;
    }
    scanned = true;
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &dir : dirs) {
        QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            KDesktopFile file(path);
            const QString wmClass = file.desktopGroup().readEntry("StartupWMClass").toLower();
            if (!wmClass.isEmpty() && !classes.contains(wmClass)) {
                classes.insert(wmClass, path);
            }
        }
    }
    return classes;
}

QString lookupName(const QString &windowClass)
{
    static QHash<QString, QString> cache;
    const auto cached = cache.constFind(windowClass);
    if (cached != cache.constEnd()) {
        return *cached;
    }
    QString name;
    QStringList parts = windowClass.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    std::reverse(parts.begin(), parts.end());
    for (const QString &part : std::as_const(parts)) {
        name = idName(part);
        if (name.isEmpty() && part != part.toLower()) {
            name = idName(part.toLower());
        }
        if (!name.isEmpty()) {
            break;
        }
    }
    if (name.isEmpty()) {
        for (const QString &part : std::as_const(parts)) {
            name = desktopName(startupClasses().value(part.toLower()));
            if (!name.isEmpty()) {
                break;
            }
        }
    }
    if (!windowClass.isEmpty()) {
        cache.insert(windowClass, name);
    }
    return name;
}

QString captionName(const QString &caption)
{
    for (const QString &separator : {QStringLiteral(" — "), QStringLiteral(" – "), QStringLiteral(" - ")}) {
        const int at = caption.lastIndexOf(separator);
        if (at > 0) {
            return caption.mid(at + separator.size()).trimmed();
        }
    }
    return caption.trimmed();
}

}

QString appName(const QString &windowClass, const QString &desktopFile, const QString &caption)
{
    QString name = lookupName(windowClass);
    if (name.isEmpty()) {
        name = idName(desktopFile);
    }
    if (name.isEmpty()) {
        name = captionName(caption);
    }
    return name;
}

}
