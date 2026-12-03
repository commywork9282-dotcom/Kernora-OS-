// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "greetersync.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <grp.h>
#include <unistd.h>

#include <algorithm>
#include <vector>

static const QString GreeterSettings = QStringLiteral("/usr/share/sddm/themes/kernora/theme.conf.user");
static const QString GreeterHelper = QStringLiteral("/usr/libexec/kernora-greeter-background");
static constexpr int SettleDelay = 4000;
static constexpr int RecentWallpapers = 4;

static bool administrator()
{
    const struct group *sudo = getgrnam("sudo");
    if (!sudo) {
        return false;
    }
    const int count = getgroups(0, nullptr);
    if (count <= 0) {
        return false;
    }
    std::vector<gid_t> groups(count);
    if (getgroups(count, groups.data()) < 0) {
        return false;
    }
    return std::find(groups.cbegin(), groups.cend(), sudo->gr_gid) != groups.cend();
}

static QString packageImage(const QString &path, bool dark)
{
    const QFileInfo package(path);
    if (!package.isDir()) {
        return path;
    }
    const QStringList folders = dark ? QStringList{QStringLiteral("images_dark"), QStringLiteral("images")} : QStringList{QStringLiteral("images")};
    const QStringList filters{QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.webp")};
    for (const QString &folder : folders) {
        const QDir images(package.absoluteFilePath() + QStringLiteral("/contents/") + folder);
        QString best;
        qint64 bestArea = -1;
        for (const QFileInfo &file : images.entryInfoList(filters, QDir::Files)) {
            const QStringList size = file.completeBaseName().split(QLatin1Char('x'));
            qint64 area = size.size() == 2 ? size.at(0).toLongLong() * size.at(1).toLongLong() : 0;
            if (area <= 0) {
                const QSize read = QImageReader(file.absoluteFilePath()).size();
                area = qint64(read.width()) * read.height();
            }
            if (area > bestArea) {
                bestArea = area;
                best = file.absoluteFilePath();
            }
        }
        if (!best.isEmpty()) {
            return best;
        }
    }
    return {};
}

GreeterSync::GreeterSync()
    : m_appletsrc(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/plasma-org.kde.plasma.desktop-appletsrc"))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &GreeterSync::sync);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &GreeterSync::schedule);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        if (signature() != m_seen) {
            schedule();
        }
    });
    m_watcher.addPath(QFileInfo(m_appletsrc).absolutePath());
    watch();
    m_timer.start(SettleDelay * 3);
}

void GreeterSync::watch()
{
    if (QFileInfo::exists(m_appletsrc) && !m_watcher.files().contains(m_appletsrc)) {
        m_watcher.addPath(m_appletsrc);
    }
}

QString GreeterSync::signature() const
{
    const QString config = QFileInfo(m_appletsrc).absolutePath();
    QStringList stamps;
    for (const QString &name : {QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"), QStringLiteral("kernorarc"), QStringLiteral("kdeglobals"),
                                 QStringLiteral("kdedefaults/kdeglobals")}) {
        stamps.append(QString::number(QFileInfo(config + QLatin1Char('/') + name).lastModified().toMSecsSinceEpoch()));
    }
    return stamps.join(QLatin1Char(':'));
}

void GreeterSync::schedule()
{
    watch();
    m_timer.start(SettleDelay);
}

GreeterSync::Wallpaper GreeterSync::desktopWallpaper() const
{
    KConfig config(m_appletsrc, KConfig::SimpleConfig);
    const KConfigGroup containments = config.group(QStringLiteral("Containments"));
    QStringList ids = containments.groupList();
    std::sort(ids.begin(), ids.end(), [](const QString &a, const QString &b) {
        return a.toInt() < b.toInt();
    });
    Wallpaper first;
    Wallpaper primary;
    for (const QString &id : std::as_const(ids)) {
        const KConfigGroup containment = containments.group(id);
        const QString type = containment.readEntry("plugin");
        Wallpaper candidate;
        candidate.plugin = containment.readEntry("wallpaperplugin");
        if (candidate.plugin.isEmpty() || (type != QLatin1String("org.kde.desktopcontainment") && type != QLatin1String("org.kde.plasma.folder"))) {
            continue;
        }
        if (candidate.plugin == QLatin1String("org.kde.image")) {
            const QString image = containment.group(QStringLiteral("Wallpaper")).group(QStringLiteral("org.kde.image")).group(QStringLiteral("General")).readEntry("Image");
            const QUrl url(image);
            candidate.image = url.isLocalFile() ? url.toLocalFile() : image;
            candidate.source = candidate.image;
        }
        if (first.plugin.isEmpty()) {
            first = candidate;
        }
        if (primary.plugin.isEmpty() && containment.readEntry("lastScreen", -1) == 0) {
            primary = candidate;
        }
    }
    Wallpaper found = primary.plugin.isEmpty() ? first : primary;
    const QString configDir = QFileInfo(m_appletsrc).absolutePath();
    KConfig style(configDir + QStringLiteral("/kernorarc"), KConfig::SimpleConfig);
    found.colour = style.group(QStringLiteral("Style")).readEntry("colour", QStringLiteral("kernora"));
    const KConfigGroup clock = style.group(QStringLiteral("LockClock"));
    static const QRegularExpression clockColour(QStringLiteral("^(default|[A-Z]+)$"));
    QString clockColourId = clock.readEntry("colour", QStringLiteral("default"));
    if (!clockColour.match(clockColourId).hasMatch()) {
        clockColourId = QStringLiteral("default");
    }
    static const QStringList clockFaces{QStringLiteral("flex"), QStringLiteral("overlap"), QStringLiteral("bignum"), QStringLiteral("handwritten"),
                                         QStringLiteral("calligraphy"), QStringLiteral("inflate"), QStringLiteral("weather"), QStringLiteral("growth"),
                                         QStringLiteral("metro")};
    QString clockFace = clock.readEntry("style", QStringLiteral("flex"));
    if (!clockFaces.contains(clockFace)) {
        clockFace = QStringLiteral("flex");
    }
    found.clock = QStringLiteral("%1:%2:%3:%4:%5:%6")
                      .arg(std::clamp(clock.readEntry("preset", 3), 0, 6))
                      .arg(clock.readEntry("round", true) ? 1 : 0)
                      .arg(clockColourId)
                      .arg(std::clamp(clock.readEntry("tone", 75), 0, 100))
                      .arg(clock.readEntry("large", true) ? 1 : 0)
                      .arg(clockFace);
    static const QRegularExpression custom(QStringLiteral("^(custom-[0-9]{1,3}(-(spritz|vibrant|expressive))?|[a-z]+(-[a-z]+)*-(spritz|vibrant|expressive))$"));
    if (custom.match(found.colour).hasMatch()) {
        const QString palette = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/palettes/%1.conf").arg(found.colour));
        found.colour = palette.isEmpty() ? QStringLiteral("kernora")
                                         : KConfig(palette, KConfig::SimpleConfig).group(QStringLiteral("Colour")).readEntry("nearest", QStringLiteral("kernora"));
    }
    static const QRegularExpression colourName(QStringLiteral("^[a-z]+(-[a-z]+)*$"));
    if (!colourName.match(found.colour).hasMatch()) {
        found.colour = QStringLiteral("kernora");
    }
    QString scheme;
    for (const QString &path : {configDir + QStringLiteral("/kdeglobals"), configDir + QStringLiteral("/kdedefaults/kdeglobals")}) {
        KConfig globals(path, KConfig::SimpleConfig);
        scheme = globals.group(QStringLiteral("General")).readEntry("ColorScheme");
        if (!scheme.isEmpty()) {
            break;
        }
    }
    static const QRegularExpression kernoraScheme(QStringLiteral("^Kernora[A-Za-z0-9]*(Dark|Light)$"));
    const QRegularExpressionMatch schemeMatch = kernoraScheme.match(scheme);
    found.mode = schemeMatch.hasMatch() && schemeMatch.captured(1) == QLatin1String("Light") ? QStringLiteral("light") : QStringLiteral("dark");
    if (found.plugin == QLatin1String("org.kde.image")) {
        found.image = packageImage(found.image, found.mode == QLatin1String("dark"));
        const QFileInfo picture(found.image);
        if (found.image.isEmpty() || !picture.isFile()) {
            return {};
        }
        found.stamp = picture.lastModified().toSecsSinceEpoch();
        return found;
    }
    static const QRegularExpression live(QStringLiteral("^org\\.kernora\\.[a-z]+$"));
    if (!live.match(found.plugin).hasMatch()) {
        return {};
    }
    return found;
}

bool GreeterSync::alreadySynced(const Wallpaper &wallpaper) const
{
    KConfig greeter(GreeterSettings, KConfig::SimpleConfig);
    const KConfigGroup general = greeter.group(QStringLiteral("General"));
    if (general.readEntry("wallpaper") != wallpaper.plugin) {
        return false;
    }
    if (wallpaper.plugin == QLatin1String("org.kde.image") && general.readEntry("wallpaperImage").isEmpty()) {
        return false;
    }
    if (general.readEntry("colour") != wallpaper.colour || general.readEntry("mode") != wallpaper.mode
        || general.readEntry("clock") != wallpaper.clock) {
        return false;
    }
    const KConfigGroup state = KSharedConfig::openStateConfig()->group(QStringLiteral("Greeter"));
    return state.readEntry("plugin") == wallpaper.plugin && state.readEntry("image") == wallpaper.image
        && state.readEntry("stamp", qint64(0)) == wallpaper.stamp && state.readEntry("colour") == wallpaper.colour
        && state.readEntry("mode") == wallpaper.mode && state.readEntry("clock") == wallpaper.clock;
}

void GreeterSync::remember(const Wallpaper &wallpaper) const
{
    const QString entry = wallpaper.plugin == QLatin1String("org.kde.image") ? QUrl::fromLocalFile(wallpaper.source).toString() : wallpaper.plugin;
    if (wallpaper.plugin.isEmpty() || (wallpaper.plugin == QLatin1String("org.kde.image") && wallpaper.source.isEmpty())) {
        return;
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kernora");
    QDir().mkpath(folder);
    KConfig file(folder + QStringLiteral("/wallpapers"), KConfig::SimpleConfig);
    KConfigGroup group = file.group(QStringLiteral("Wallpaper"));
    QStringList recent = group.readEntry("Recent", QStringList());
    if (!recent.isEmpty() && recent.first() == entry) {
        return;
    }
    recent.removeAll(entry);
    recent.prepend(entry);
    while (recent.size() > RecentWallpapers) {
        recent.removeLast();
    }
    group.writeEntry("Recent", recent);
    file.sync();
}

void GreeterSync::sync()
{
    m_seen = signature();
    const Wallpaper wallpaper = desktopWallpaper();
    remember(wallpaper);
    if (m_process) {
        m_again = true;
        return;
    }
    if (wallpaper.plugin.isEmpty() || alreadySynced(wallpaper) || !administrator() || !QFileInfo::exists(GreeterHelper)) {
        return;
    }
    const QStringList arguments{GreeterHelper, wallpaper.plugin, wallpaper.image, wallpaper.colour, wallpaper.mode, wallpaper.clock};
    QProcess *process = new QProcess(this);
    m_process = process;
    connect(process, &QProcess::finished, this, [this, process, wallpaper](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0) {
            KConfigGroup state = KSharedConfig::openStateConfig()->group(QStringLiteral("Greeter"));
            state.writeEntry("plugin", wallpaper.plugin);
            state.writeEntry("image", wallpaper.image);
            state.writeEntry("stamp", wallpaper.stamp);
            state.writeEntry("colour", wallpaper.colour);
            state.writeEntry("mode", wallpaper.mode);
            state.writeEntry("clock", wallpaper.clock);
            state.sync();
        }
        process->deleteLater();
        m_process = nullptr;
        if (m_again) {
            m_again = false;
            schedule();
        }
    });
    process->start(QStringLiteral("pkexec"), arguments);
}
