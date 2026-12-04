// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appiconsync.h"
#include "appicons.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KService>
#include <KSycoca>

#include <algorithm>

namespace
{
constexpr int SettleDelay = 1500;
constexpr int TasksDelay = 2000;
constexpr int Version = 3;

QString userIcons()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons");
}

QStringList iconBases()
{
    QStringList bases = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"), QStandardPaths::LocateDirectory);
    bases.removeDuplicates();
    return bases;
}

QString sourceApps(const QString &theme)
{
    return userIcons() + QLatin1Char('/') + theme + QStringLiteral("/source/apps");
}

QStringList systemIconBases()
{
    QStringList bases = iconBases();
    bases.removeAll(userIcons());
    return bases;
}

QSet<QString> kernoraIcons()
{
    QSet<QString> names;
    for (const QString &base : systemIconBases()) {
        QDirIterator it(base + QStringLiteral("/Kernora/scalable"), {QStringLiteral("*.svg")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            names.insert(QFileInfo(it.next()).completeBaseName());
        }
    }
    return names;
}

QStringList inheritedThemes()
{
    for (const QString &base : systemIconBases()) {
        const QString path = base + QStringLiteral("/Kernora/index.theme");
        if (!QFileInfo::exists(path)) {
            continue;
        }
        KConfig index(path, KConfig::SimpleConfig);
        const QStringList inherits = index.group(QStringLiteral("Icon Theme")).readEntry("Inherits", QStringList());
        if (!inherits.isEmpty()) {
            return inherits;
        }
    }
    return {QStringLiteral("breeze-dark"), QStringLiteral("breeze"), QStringLiteral("hicolor")};
}

int score(const QFileInfo &file, const QString &themeDir)
{
    const QString suffix = file.suffix().toLower();
    if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
        return 100000;
    }
    static const QRegularExpression size(QStringLiteral("(?:^|/)(\\d+)(?:x\\d+)?(?:@(\\d+)x?)?(?:/|$)"));
    int best = 0;
    auto matches = size.globalMatch(QDir(themeDir).relativeFilePath(file.absolutePath()));
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        best = std::max(best, match.captured(1).toInt() * std::max(1, match.captured(2).toInt()));
    }
    return best;
}

QHash<QString, QString> findSources(const QSet<QString> &names)
{
    QHash<QString, QString> sources;
    for (const QString &theme : inheritedThemes()) {
        QHash<QString, QPair<int, QString>> found;
        for (const QString &base : iconBases()) {
            const QString themeDir = base + QLatin1Char('/') + theme;
            if (!QFileInfo(themeDir).isDir()) {
                continue;
            }
            QDirIterator it(themeDir, {QStringLiteral("*.png"), QStringLiteral("*.svg"), QStringLiteral("*.svgz")}, QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QFileInfo info(it.next());
                const QString name = info.completeBaseName();
                if (!names.contains(name) || sources.contains(name) || !info.absolutePath().contains(QLatin1String("/apps"))) {
                    continue;
                }
                const int value = score(info, themeDir);
                const auto existing = found.constFind(name);
                if (existing == found.constEnd() || value > existing->first) {
                    found.insert(name, {value, info.absoluteFilePath()});
                }
            }
        }
        for (auto it = found.cbegin(); it != found.cend(); ++it) {
            sources.insert(it.key(), it->second);
        }
    }
    for (const QString &name : names) {
        if (sources.contains(name)) {
            continue;
        }
        for (const QString &suffix : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
            const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("pixmaps/") + name + suffix);
            if (!path.isEmpty()) {
                sources.insert(name, path);
                break;
            }
        }
    }
    return sources;
}

AppIcons::Palette fallback(const QString &theme)
{
    static const QRegularExpression container(QStringLiteral("<circle[^>]*\\bfill=\"(#[0-9A-Fa-f]{6})\""));
    static const QRegularExpression ink(QStringLiteral("<g fill=\"(#[0-9A-Fa-f]{6})\""));
    for (const QString &name : {theme, QStringLiteral("Kernora")}) {
        QStringList paths{sourceApps(name) + QStringLiteral("/org.kernora.settings.svg")};
        for (const QString &base : systemIconBases()) {
            paths << base + QLatin1Char('/') + name + QStringLiteral("/scalable/apps/org.kernora.settings.svg");
        }
        for (const QString &path : std::as_const(paths)) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QString text = QString::fromUtf8(file.readAll());
            const QRegularExpressionMatch background = container.match(text);
            const QRegularExpressionMatch glyph = ink.match(text);
            if (background.hasMatch() && glyph.hasMatch()) {
                return {QColor(background.captured(1)), QColor(glyph.captured(1))};
            }
        }
    }
    return {QColor(0xff, 0xdb, 0xcc), QColor(0x37, 0x0e, 0x00)};
}

AppIcons::Palette themedColours(const QString &theme, bool dark)
{
    const QString key = dark ? QStringLiteral("X-Kernora-ThemedDark") : QStringLiteral("X-Kernora-ThemedLight");
    for (const QString &name : {theme, QStringLiteral("Kernora")}) {
        for (const QString &base : iconBases()) {
            const QString path = base + QLatin1Char('/') + name + QStringLiteral("/index.theme");
            if (!QFileInfo::exists(path)) {
                continue;
            }
            KConfig index(path, KConfig::SimpleConfig);
            const QStringList pair = index.group(QStringLiteral("Icon Theme")).readEntry(key, QStringList());
            if (pair.size() == 2 && QColor::isValidColorName(pair.at(0)) && QColor::isValidColorName(pair.at(1))) {
                return {QColor(pair.at(0)), QColor(pair.at(1))};
            }
        }
    }
    const AppIcons::Palette tonal = fallback(theme);
    return dark ? AppIcons::Palette{tonal.foreground, tonal.background} : tonal;
}

QHash<QString, QString> ownIcons(const QString &theme)
{
    QHash<QString, QString> found;
    QStringList themes{theme};
    if (theme != QLatin1String("Kernora")) {
        themes << QStringLiteral("Kernora");
    }
    for (const QString &name : std::as_const(themes)) {
        QStringList folders{sourceApps(name)};
        for (const QString &base : systemIconBases()) {
            folders << base + QLatin1Char('/') + name + QStringLiteral("/scalable/apps");
        }
        for (const QString &folder : std::as_const(folders)) {
            QDirIterator it(folder, {QStringLiteral("*.svg")}, QDir::Files);
            while (it.hasNext()) {
                const QFileInfo info(it.next());
                if (!found.contains(info.completeBaseName())) {
                    found.insert(info.completeBaseName(), info.absoluteFilePath());
                }
            }
        }
    }
    return found;
}

AppIcons::Layers layersFor(const QString &path, bool ownIcon)
{
    if (ownIcon) {
        QFile source(path);
        if (source.open(QIODevice::ReadOnly)) {
            const AppIcons::Layers layers = AppIcons::own(source.readAll());
            if (!layers.isNull()) {
                return layers;
            }
        }
    }
    const QImage icon = AppIcons::load(path);
    return icon.isNull() ? AppIcons::Layers{} : AppIcons::wrap(icon);
}

QSet<QString> serviceIcons()
{
    static const QRegularExpression suffix(QStringLiteral("\\.(png|svgz?|xpm)$"));
    QSet<QString> names;
    const KService::List services = KService::allServices();
    for (const KService::Ptr &service : services) {
        QString icon = service->icon();
        if (!service->isApplication() || icon.isEmpty() || icon.startsWith(QLatin1Char('/'))) {
            continue;
        }
        icon.remove(suffix);
        names.insert(icon);
    }
    return names;
}

QSet<QString> applicationIcons()
{
    static const QRegularExpression suffix(QStringLiteral("\\.(png|svgz?|xpm)$"));
    const QSet<QString> provided = kernoraIcons();
    QSet<QString> names;
    const KService::List services = KService::allServices();
    for (const KService::Ptr &service : services) {
        if (!service->isApplication() || service->noDisplay()) {
            continue;
        }
        QString icon = service->icon();
        if (icon.isEmpty() || icon.startsWith(QLatin1Char('/')) || icon.startsWith(QLatin1String("org.kernora."))) {
            continue;
        }
        icon.remove(suffix);
        if (!provided.contains(icon)) {
            names.insert(icon);
        }
    }
    return names;
}

QString androidEntries()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
}

QString androidPicture(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/waydroid/data/icons/") + name.mid(9)
        + QStringLiteral(".png");
}

QHash<QString, QString> androidIcons()
{
    QHash<QString, QString> icons;
    const QDir folder(androidEntries());
    const QStringList files = folder.entryList({QStringLiteral("waydroid.*.desktop")}, QDir::Files);
    for (const QString &file : files) {
        const QString name = file.chopped(8);
        const QString picture = androidPicture(name);
        const KDesktopFile entry(folder.filePath(file));
        const QString icon = entry.readIcon();
        if (!entry.noDisplay() && (icon == picture || icon == name) && QFileInfo::exists(picture)) {
            icons.insert(name, picture);
        }
    }
    return icons;
}

bool pointAndroidIcons(const QSet<QString> &themed)
{
    bool changed = false;
    const QStringList folders{androidEntries(), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)};
    for (const QString &path : folders) {
        const QDir folder(path);
        const QStringList files = folder.entryList({QStringLiteral("waydroid.*.desktop")}, QDir::Files);
        for (const QString &file : files) {
            const QString name = file.chopped(8);
            const QString picture = androidPicture(name);
            QFile entry(folder.filePath(file));
            if (!entry.open(QIODevice::ReadOnly)) {
                continue;
            }
            QStringList lines = QString::fromUtf8(entry.readAll()).split(QLatin1Char('\n'));
            entry.close();
            bool main = false;
            bool edited = false;
            for (QString &line : lines) {
                if (line.startsWith(QLatin1Char('['))) {
                    main = line == QLatin1String("[Desktop Entry]");
                } else if (main && line.startsWith(QLatin1String("Icon="))) {
                    const QString current = line.mid(5);
                    const QString wanted = themed.contains(name) ? name : current == name ? picture : current;
                    if (current != wanted) {
                        line = QStringLiteral("Icon=") + wanted;
                        edited = true;
                    }
                }
            }
            if (!edited) {
                continue;
            }
            QSaveFile out(entry.fileName());
            if (out.open(QIODevice::WriteOnly) && out.write(lines.join(QLatin1Char('\n')).toUtf8()) >= 0 && out.commit()) {
                changed = true;
            }
        }
    }
    return changed;
}

void refreshTasks()
{
    QFile rules(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/taskmanagerrulesrc"));
    if (rules.open(QIODevice::ReadWrite)) {
        rules.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
    }
}

bool androidPointed()
{
    KSycoca::self()->ensureCacheValid();
    QTimer::singleShot(TasksDelay, &refreshTasks);
    return true;
}
}

AppIconSync::AppIconSync()
    : m_kernorarc(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kernorarc"))
    , m_kdeglobals(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        m_kernorarcSeen = QFileInfo(m_kernorarc).lastModified();
        m_kdeglobalsSeen = QFileInfo(m_kdeglobals).lastModified();
        syncNow();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        if (QFileInfo(m_kernorarc).lastModified() != m_kernorarcSeen || QFileInfo(m_kdeglobals).lastModified() != m_kdeglobalsSeen) {
            schedule();
        }
    });
    m_watcher.addPath(QFileInfo(m_kernorarc).absolutePath());
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, &AppIconSync::schedule);
    m_timer.start(SettleDelay * 2);
}

void AppIconSync::schedule()
{
    m_timer.start(SettleDelay);
}

bool AppIconSync::syncNow()
{
    KConfig globals(QStringLiteral("kdeglobals"));
    const QString theme = globals.group(QStringLiteral("Icons")).readEntry("Theme", QString());
    if (!theme.startsWith(QLatin1String("Kernora"))) {
        return pointAndroidIcons({}) && androidPointed();
    }
    if (KService::allServices().isEmpty()) {
        return false;
    }
    const bool dark = !globals.group(QStringLiteral("General")).readEntry("ColorScheme", QStringLiteral("KernoraDark")).endsWith(QLatin1String("Light"));
    KConfig kernora(QStringLiteral("kernorarc"), KConfig::SimpleConfig);
    const KConfigGroup settings = kernora.group(QStringLiteral("Icons"));
    const bool original = settings.readEntry("originalShapes", false);
    const QString style = settings.readEntry("style", settings.readEntry("themedApps", false) ? QStringLiteral("minimal") : QStringLiteral("default"));
    const bool themed = !original && style == QLatin1String("minimal");
    const AppIcons::Shape shape = AppIcons::shapeFromKey(settings.readEntry("shape", QStringLiteral("circle")));
    const AppIcons::Palette colours = themedColours(theme, dark);
    const QString mode = QStringLiteral("%1|%2|%3|%4")
                             .arg(themed ? QStringLiteral("themed") : QStringLiteral("standard"), AppIcons::shapeKey(shape),
                                  themed ? colours.background.name() : QString(), themed ? colours.foreground.name() : QString());

    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kernora");
    QDir().mkpath(state);
    KConfig manifestFile(state + QStringLiteral("/app-icons"), KConfig::SimpleConfig);
    KConfigGroup manifest = manifestFile.group(QStringLiteral("Icons"));

    QHash<QString, QPair<QString, bool>> wanted;
    if (!original) {
        const QHash<QString, QString> sources = findSources(applicationIcons());
        for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
            wanted.insert(it.key(), {it.value(), false});
        }
        const QHash<QString, QString> own = ownIcons(theme);
        const QSet<QString> used = serviceIcons();
        for (auto it = own.cbegin(); it != own.cend(); ++it) {
            if (used.contains(it.key())) {
                wanted.insert(theme + QLatin1Char('/') + it.key(), {it.value(), true});
            }
        }
        if (themed) {
            const QHash<QString, QString> android = androidIcons();
            for (auto it = android.cbegin(); it != android.cend(); ++it) {
                wanted.insert(it.key(), {it.value(), false});
            }
        }
    }

    const auto fileFor = [](const QString &entry) -> QString {
        const int slash = entry.indexOf(QLatin1Char('/'));
        const QString dir = slash < 0 ? QStringLiteral("Kernora") : entry.left(slash);
        return userIcons() + QLatin1Char('/') + dir + QStringLiteral("/scalable/apps/") + entry.mid(slash + 1) + QStringLiteral(".svg");
    };

    bool changed = false;
    QSet<QString> kept;
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
        const QString &entry = it.key();
        const QString &path = it->first;
        const QString file = fileFor(entry);
        const QString signature = QStringLiteral("%1|%2|%3|%4")
                                      .arg(QString::number(Version), path, QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch()), mode);
        if (manifest.readEntry(entry, QString()) == signature && QFileInfo::exists(file)) {
            kept.insert(entry);
            continue;
        }
        const AppIcons::Layers layers = layersFor(path, it->second);
        if (layers.isNull()) {
            continue;
        }
        QDir().mkpath(QFileInfo(file).absolutePath());
        QSaveFile out(file);
        if (!out.open(QIODevice::WriteOnly)) {
            continue;
        }
        out.write(AppIcons::svg(themed ? AppIcons::themed(layers, shape, colours) : AppIcons::standard(layers, shape)));
        if (out.commit()) {
            manifest.writeEntry(entry, signature);
            kept.insert(entry);
            changed = true;
        }
    }
    QSet<QString> android;
    for (const QString &entry : std::as_const(kept)) {
        if (entry.startsWith(QLatin1String("waydroid."))) {
            android.insert(entry);
        }
    }
    const bool pointed = pointAndroidIcons(android);
    const QStringList listed = manifest.keyList();
    for (const QString &entry : listed) {
        if (!kept.contains(entry)) {
            const QString file = fileFor(entry);
            QFile::remove(file);
            const int slash = entry.indexOf(QLatin1Char('/'));
            const QString original = slash < 0 ? QString() : sourceApps(entry.left(slash)) + QLatin1Char('/') + entry.mid(slash + 1) + QStringLiteral(".svg");
            if (!original.isEmpty() && QFileInfo::exists(original)) {
                QFile::copy(original, file);
            }
            manifest.deleteEntry(entry);
            changed = true;
        }
    }
    if (changed) {
        manifestFile.sync();
        QDBusMessage theme = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
        theme.setArguments({4, 0});
        QDBusConnection::sessionBus().send(theme);
        QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
        message << 0;
        QDBusConnection::sessionBus().send(message);
    }
    if (pointed) {
        changed = androidPointed();
    }
    return changed;
}

QImage AppIconSync::preview(const QString &name, const QString &style, const QString &shapeKey, bool dark)
{
    QString theme = KConfig(QStringLiteral("kdeglobals")).group(QStringLiteral("Icons")).readEntry("Theme", QString());
    if (!theme.startsWith(QLatin1String("Kernora"))) {
        theme = QStringLiteral("Kernora");
    }
    QString path = ownIcons(theme).value(name);
    const bool ownIcon = !path.isEmpty();
    if (!ownIcon) {
        path = findSources({name}).value(name);
    }
    if (path.isEmpty()) {
        return {};
    }
    if (style == QLatin1String("original")) {
        return AppIcons::load(path);
    }
    const AppIcons::Shape shape = AppIcons::shapeFromKey(shapeKey);
    const AppIcons::Layers layers = layersFor(path, ownIcon);
    if (layers.isNull()) {
        return {};
    }
    return style == QLatin1String("minimal") ? AppIcons::themed(layers, shape, themedColours(theme, dark)) : AppIcons::standard(layers, shape);
}
