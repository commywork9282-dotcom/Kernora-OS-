// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appearance.h"
#include "wallpapercolours.h"

#include <QColor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QUrl>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginMetaData>
#include <KSharedConfig>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

struct Appearance::Switch {
    QList<QPair<QString, QString>> steps;
    QJSValue callback;
    bool ok = true;
    bool icons = false;
};

Appearance::Appearance(QObject *parent)
    : QObject(parent)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals"))))
{
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("General")) {
            Q_EMIT darkChanged();
        }
    });
}

bool Appearance::dark() const
{
    const KConfigGroup general(KSharedConfig::openConfig(QStringLiteral("kdeglobals")), QStringLiteral("General"));
    return !general.readEntry("ColorScheme", QStringLiteral("KernoraDark")).endsWith(QLatin1String("Light"));
}

QString Appearance::generation() const
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    config->reparseConfiguration();
    const QString value = KConfigGroup(config, QStringLiteral("Style")).readEntry("generation", QStringLiteral("md3"));
    return value == QLatin1String("md1") || value == QLatin1String("md2") ? value : QStringLiteral("md3");
}

static QString paletteFile(const QString &colour)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/palettes/%1.conf").arg(colour));
}

static const QString CustomColourTool = QStringLiteral("/usr/libexec/kernora-custom-colour");

static int customHueOf(const QString &colour)
{
    static const QRegularExpression pattern(QStringLiteral("^custom-([0-9]{1,3})$"));
    const QRegularExpressionMatch match = pattern.match(colour);
    if (!match.hasMatch()) {
        return -1;
    }
    const int hue = match.captured(1).toInt();
    return hue < 360 && colour == QStringLiteral("custom-%1").arg(hue) ? hue : -1;
}

static const QString TonalSpot = QStringLiteral("tonal-spot");
static const QStringList StyleRoles{QStringLiteral("surfaceBright"),
                                    QStringLiteral("surfaceDim"),
                                    QStringLiteral("onSurface"),
                                    QStringLiteral("onSurfaceVariant"),
                                    QStringLiteral("primary"),
                                    QStringLiteral("onPrimary"),
                                    QStringLiteral("secondaryContainer"),
                                    QStringLiteral("onSecondaryContainer"),
                                    QStringLiteral("tertiary"),
                                    QStringLiteral("primaryFixed"),
                                    QStringLiteral("secondaryFixed"),
                                    QStringLiteral("tertiaryFixed"),
                                    QStringLiteral("onPrimaryFixedVariant"),
                                    QStringLiteral("primaryContainer"),
                                    QStringLiteral("onPrimaryContainer"),
                                    QStringLiteral("surfaceContainerHighest"),
                                    QStringLiteral("outline")};
static const QStringList StyleNames{QStringLiteral("spritz"), TonalSpot, QStringLiteral("vibrant"), QStringLiteral("expressive")};

static std::pair<QString, QString> splitColour(const QString &colour)
{
    static const QRegularExpression pattern(QStringLiteral("^(.+)-(spritz|vibrant|expressive)$"));
    const QRegularExpressionMatch match = pattern.match(colour);
    return match.hasMatch() ? std::pair{match.captured(1), match.captured(2)} : std::pair{colour, TonalSpot};
}

static bool hasStyles(const QString &base)
{
    if (customHueOf(base) >= 0) {
        return true;
    }
    const QString file = paletteFile(base);
    if (file.isEmpty() || splitColour(base).second != TonalSpot) {
        return false;
    }
    const KConfig palette(file, KConfig::SimpleConfig);
    return palette.group(QStringLiteral("Styles")).hasKey("vibrant_dark") && palette.group(QStringLiteral("Colour")).readEntry("style", TonalSpot) == TonalSpot;
}

static bool generatedColour(const QString &colour)
{
    const auto [base, style] = splitColour(colour);
    return style == TonalSpot ? customHueOf(base) >= 0 : hasStyles(base);
}

static QVariantMap styleRoles(const QString &packed)
{
    QVariantMap roles;
    if (packed.size() != StyleRoles.size() * 6) {
        return roles;
    }
    for (qsizetype i = 0; i < StyleRoles.size(); ++i) {
        roles.insert(StyleRoles.at(i), QString(QLatin1Char('#') + packed.mid(i * 6, 6)));
    }
    return roles;
}

template<typename Lookup>
static QVariantMap styleTable(Lookup packed)
{
    QVariantMap styles;
    for (const QString &style : StyleNames) {
        QVariantMap modes;
        for (const QString &mode : {QStringLiteral("dark"), QStringLiteral("light")}) {
            const QVariantMap roles = styleRoles(packed(style, mode));
            if (!roles.isEmpty()) {
                modes.insert(mode, roles);
            }
        }
        if (modes.size() == 2) {
            styles.insert(style, modes);
        }
    }
    return styles.contains(TonalSpot) ? styles : QVariantMap();
}

static void renderFace(const QString &colour)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kernora/faces/");
    QSvgRenderer renderer(folder + colour + QStringLiteral(".svg"));
    if (!renderer.isValid()) {
        return;
    }
    QImage image(512, 512, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    painter.end();
    QSaveFile out(folder + colour + QStringLiteral(".png"));
    if (out.open(QIODevice::WriteOnly) && image.save(&out, "PNG")) {
        out.commit();
    }
}

static QString colourSuffix(const QString &colour)
{
    if (colour == QLatin1String("kernora")) {
        return QString();
    }
    QString suffix;
    const QStringList parts = colour.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        suffix += part.left(1).toUpper() + part.mid(1);
    }
    return suffix;
}

QString Appearance::colour() const
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    config->reparseConfiguration();
    const QString value = KConfigGroup(config, QStringLiteral("Style")).readEntry("colour", QStringLiteral("kernora"));
    return value != QLatin1String("kernora") && paletteFile(value).isEmpty() ? QStringLiteral("kernora") : value;
}

QVariantList Appearance::colours() const
{
    const bool russian = KLocalizedString::languages().value(0).startsWith(QLatin1String("ru"));
    QList<QPair<int, QVariantMap>> found;
    QStringList seen;
    const QStringList roots = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/palettes"),
                                                        QStandardPaths::LocateDirectory);
    for (const QString &root : roots) {
        const auto files = QDir(root).entryInfoList({QStringLiteral("*.conf")}, QDir::Files, QDir::Name);
        for (const QFileInfo &file : files) {
            KConfig palette(file.absoluteFilePath(), KConfig::SimpleConfig);
            const KConfigGroup group(&palette, QStringLiteral("Colour"));
            const QString id = group.readEntry("id", file.completeBaseName());
            if (seen.contains(id) || generatedColour(id)) {
                continue;
            }
            seen.append(id);
            QVariantMap entry{{QStringLiteral("id"), id},
                              {QStringLiteral("name"), group.readEntry(russian ? "name_ru" : "name", id)}};
            for (const QString &mode : {QStringLiteral("dark"), QStringLiteral("light")}) {
                QVariantMap swatch;
                for (const QString &role : {QStringLiteral("primary"), QStringLiteral("secondaryContainer"), QStringLiteral("tertiary")}) {
                    swatch.insert(role, QString(QLatin1Char('#') + group.readEntry(QString(mode + QLatin1Char('_') + role), QStringLiteral("808080"))));
                }
                entry.insert(mode, swatch);
            }
            const KConfigGroup styles(&palette, QStringLiteral("Styles"));
            const QVariantMap table = styleTable([&styles](const QString &style, const QString &mode) {
                return styles.readEntry(QString(style + QLatin1Char('_') + mode), QString());
            });
            if (!table.isEmpty()) {
                entry.insert(QStringLiteral("styles"), table);
            }
            const KConfigGroup tones(&palette, QStringLiteral("md3-light"));
            const auto tone = [&tones](const char *key) {
                return QColor(QLatin1Char('#') + tones.readEntry(key, QStringLiteral("808080")));
            };
            const auto between = [](const QColor &a, const QColor &b) {
                return QColor((a.red() + b.red()) / 2, (a.green() + b.green()) / 2, (a.blue() + b.blue()) / 2).name();
            };
            entry.insert(QStringLiteral("previewLight"), QStringList{tone("accent1_600").name(), tone("accent1_600").name(),
                                                                     between(tone("accent2_100"), tone("accent2_200")), tone("accent3_300").name()});
            entry.insert(QStringLiteral("previewDark"), QStringList{tone("accent1_200").name(), tone("accent1_200").name(),
                                                                    between(tone("accent2_600"), tone("accent2_700")), tone("accent3_300").name()});
            found.append({group.readEntry("order", 100), entry});
        }
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
        return a.first < b.first;
    });
    QVariantList result;
    for (const auto &item : std::as_const(found)) {
        result.append(item.second);
    }
    return result;
}

int Appearance::customHue() const
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    config->reparseConfiguration();
    const int saved = KConfigGroup(config, QStringLiteral("Style")).readEntry("customHue", -1);
    return saved >= 0 && saved < 360 ? saved : customHueOf(colour());
}

QVariantMap Appearance::customColour(int hue) const
{
    static const QJsonArray table = [] {
        QFile file(QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/hues.json")));
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray();
    }();
    hue = ((hue % 360) + 360) % 360;
    QVariantMap entry = table.at(hue).toObject().toVariantMap();
    if (entry.isEmpty()) {
        return entry;
    }
    entry.insert(QStringLiteral("id"), QStringLiteral("custom-%1").arg(hue));
    entry.insert(QStringLiteral("hue"), hue);
    const QJsonObject packed = table.at(hue).toObject().value(QStringLiteral("styles")).toObject();
    const QVariantMap styles = styleTable([&packed](const QString &style, const QString &mode) {
        return packed.value(style).toObject().value(mode).toString();
    });
    entry.remove(QStringLiteral("styles"));
    if (!styles.isEmpty()) {
        entry.insert(QStringLiteral("styles"), styles);
    }
    return entry;
}

void Appearance::setCustomHue(int hue)
{
    hue = ((hue % 360) + 360) % 360;
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    KConfigGroup(config, QStringLiteral("Style")).writeEntry("customHue", hue);
    config->sync();
    Q_EMIT customHueChanged();
    prepareColour(QStringLiteral("custom-%1").arg(hue), [](bool) {});
}

void Appearance::prepareColour(const QString &colour, const std::function<void(bool)> &done)
{
    if (!generatedColour(colour)) {
        done(true);
        return;
    }
    const bool queued = m_generating == colour || m_generateQueue.contains(colour);
    if (!queued && !paletteFile(colour).isEmpty()) {
        done(true);
        return;
    }
    m_waiters[colour].append(done);
    if (!queued) {
        m_generateQueue.append(colour);
    }
    runGenerator();
}

void Appearance::runGenerator()
{
    if (!m_generating.isEmpty() || m_generateQueue.isEmpty()) {
        return;
    }
    const QString target = m_generateQueue.takeFirst();
    m_generating = target;
    QStringList arguments{target};
    for (const QString &keep : {colour(), wantedColour()}) {
        if (generatedColour(keep) && !arguments.contains(keep)) {
            arguments.append(keep);
        }
    }
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process, target](int code, QProcess::ExitStatus status) {
        generatorDone(process, target, code == 0 && status == QProcess::NormalExit);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, target](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            generatorDone(process, target, false);
        }
    });
    process->start(CustomColourTool, arguments);
}

void Appearance::generatorDone(QProcess *process, const QString &target, bool success)
{
    if (m_generating != target) {
        return;
    }
    const bool ok = success && !paletteFile(target).isEmpty();
    if (ok) {
        renderFace(target);
    }
    m_generating.clear();
    process->deleteLater();
    const auto waiters = m_waiters.take(target);
    for (const auto &waiter : waiters) {
        waiter(ok);
    }
    runGenerator();
}

void Appearance::writeTerminalColours(const QString &colour, bool dark) const
{
    const QString themes = colour == QLatin1String("kernora") ? QStringLiteral("kernora/terminal") : QStringLiteral("kernora/terminal/") + colour;
    const QString source = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                  QStringLiteral("%1/%2.toml").arg(themes, dark ? QStringLiteral("dark") : QStringLiteral("light")));
    if (source.isEmpty()) {
        return;
    }
    QFile in(source);
    if (!in.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/alacritty");
    QDir().mkpath(folder);
    QSaveFile out(folder + QStringLiteral("/kernora-colors.toml"));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(in.readAll());
        out.commit();
    }
}

QString Appearance::wantedColour() const
{
    return m_pending ? m_pendingColour : m_busy ? m_targetColour : colour();
}

QString Appearance::wantedGeneration() const
{
    return m_pending ? m_pendingGeneration : m_busy ? m_targetGeneration : generation();
}

bool Appearance::wantedDark() const
{
    return m_pending ? m_pendingDark : m_busy ? m_targetDark : dark();
}

void Appearance::setDark(bool enable, const QJSValue &callback)
{
    applyTheme(wantedColour(), wantedGeneration(), enable, callback);
}

void Appearance::setGeneration(const QString &generation, const QJSValue &callback)
{
    applyTheme(wantedColour(), generation, wantedDark(), callback);
}

void Appearance::setColour(const QString &colour, const QJSValue &callback)
{
    setColourSource(QStringLiteral("preset"));
    applyTheme(colour, wantedGeneration(), wantedDark(), callback);
}

void Appearance::setStyle(const QString &colour, bool dark, const QJSValue &callback)
{
    setColourSource(QStringLiteral("preset"));
    applyTheme(colour, wantedGeneration(), dark, callback);
}

QString Appearance::contrast() const
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    config->reparseConfiguration();
    const QString value = KConfigGroup(config, QStringLiteral("Style")).readEntry("contrast", QStringLiteral("standard"));
    return value == QLatin1String("medium") || value == QLatin1String("high") ? value : QStringLiteral("standard");
}

void Appearance::setContrast(const QString &requested, const QJSValue &callback)
{
    const QString level = requested == QLatin1String("medium") || requested == QLatin1String("high") ? requested : QStringLiteral("standard");
    if (level != contrast()) {
        auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
        KConfigGroup(config, QStringLiteral("Style")).writeEntry("contrast", level);
        config->sync();
        Q_EMIT contrastChanged();
    }
    applyTheme(wantedColour(), wantedGeneration(), wantedDark(), callback);
}

QString Appearance::colourSource() const
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    config->reparseConfiguration();
    const QString fallback = colour() == QLatin1String("kernora") ? QStringLiteral("wallpaper") : QStringLiteral("preset");
    const QString value = KConfigGroup(config, QStringLiteral("Style")).readEntry("colourSource", fallback);
    return value == QLatin1String("preset") ? value : QStringLiteral("wallpaper");
}

void Appearance::setColourSource(const QString &source)
{
    const QString previous = colourSource();
    auto config = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    KConfigGroup style(config, QStringLiteral("Style"));
    if (style.readEntry("colourSource", QString()) == source) {
        return;
    }
    style.writeEntry("colourSource", source);
    config->sync();
    if (previous != source) {
        Q_EMIT colourChanged();
    }
}

static QString wallpaperFile(const QString &wallpaper)
{
    const QUrl url(wallpaper);
    QString path = url.isLocalFile() ? url.toLocalFile() : wallpaper;
    if (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    const QFileInfo info(path);
    if (!info.isDir()) {
        return info.isFile() ? info.absoluteFilePath() : QString();
    }
    const QStringList filters{QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"), QStringLiteral("*.webp")};
    const auto images = QDir(path + QStringLiteral("/contents/images")).entryInfoList(filters, QDir::Files, QDir::Size);
    return images.isEmpty() ? QString() : images.first().absoluteFilePath();
}

QStringList Appearance::wallpaperColours(const QString &wallpaper) const
{
    static QHash<QString, QStringList> cache;
    const QString file = wallpaperFile(wallpaper);
    if (file.isEmpty()) {
        return {};
    }
    const QString key = file + QLatin1Char('@') + QString::number(QFileInfo(file).lastModified().toSecsSinceEpoch());
    const auto cached = cache.constFind(key);
    if (cached != cache.constEnd()) {
        return *cached;
    }

    struct Preset {
        QString id;
        Kernora::WallpaperColours::HueChroma cam;
    };
    QList<Preset> chromatic;
    QList<Preset> neutral;
    for (const QVariant &entry : colours()) {
        const QString id = entry.toMap().value(QStringLiteral("id")).toString();
        const QString palette = paletteFile(id);
        if (palette.isEmpty()) {
            continue;
        }
        KConfig config(palette, KConfig::SimpleConfig);
        const QColor seed(QLatin1Char('#') + KConfigGroup(&config, QStringLiteral("Colour")).readEntry("seed", QString()));
        if (!seed.isValid()) {
            continue;
        }
        const Preset preset{id, Kernora::WallpaperColours::hueChroma(seed.rgb())};
        (preset.cam.chroma >= 30.0 ? chromatic : neutral).append(preset);
    }

    const auto nearest = [](const QList<Preset> &presets, const Kernora::WallpaperColours::HueChroma &cam, bool useChroma) {
        QString best;
        double bestDistance = 0.0;
        for (const Preset &preset : presets) {
            const double hue = 180.0 - std::abs(std::abs(preset.cam.hue - cam.hue) - 180.0);
            const double distance = useChroma ? hue / 180.0 * std::min(cam.chroma, preset.cam.chroma) + std::abs(preset.cam.chroma - cam.chroma) : hue;
            if (best.isEmpty() || distance < bestDistance) {
                best = preset.id;
                bestDistance = distance;
            }
        }
        return best;
    };

    QStringList vivid;
    QStringList muted;
    for (const QRgb seed : Kernora::WallpaperColours::seedsFromFile(file)) {
        const auto cam = Kernora::WallpaperColours::hueChroma(seed);
        const bool colourful = cam.chroma >= 12.0 && !chromatic.isEmpty();
        const QString id = colourful ? nearest(chromatic, cam, false) : nearest(neutral, cam, true);
        if (!id.isEmpty() && !vivid.contains(id) && !muted.contains(id)) {
            (colourful ? vivid : muted).append(id);
        }
    }
    const QStringList result = vivid + muted;
    cache.insert(key, result);
    return result;
}

void Appearance::setWallpaperColour(const QString &colour, const QJSValue &callback)
{
    setColourSource(QStringLiteral("wallpaper"));
    applyTheme(colour, wantedGeneration(), wantedDark(), callback);
}

void Appearance::followWallpaper(const QString &wallpaper, const QJSValue &callback)
{
    const QStringList found = colourSource() == QLatin1String("wallpaper") ? wallpaperColours(wallpaper) : QStringList();
    if (!found.isEmpty()) {
        setColourSource(QStringLiteral("wallpaper"));
    }
    const QString wanted = wantedColour();
    const QString style = splitColour(wanted).second;
    QString next = found.value(0);
    if (!next.isEmpty() && style != TonalSpot && hasStyles(next)) {
        next += QLatin1Char('-') + style;
    }
    if (next.isEmpty() || next == wanted) {
        if (callback.isCallable()) {
            QJSValue(callback).call({true});
        }
        return;
    }
    applyTheme(next, wantedGeneration(), wantedDark(), callback);
}

void Appearance::apply(const QString &generation, bool enable, const QJSValue &callback)
{
    applyTheme(colour(), generation, enable, callback);
}

void Appearance::applyTheme(const QString &requestedColour, const QString &requested, bool enable, const QJSValue &callback)
{
    if (m_busy) {
        m_pending = true;
        m_pendingColour = requestedColour;
        m_pendingGeneration = requested;
        m_pendingDark = enable;
        m_pendingCallback = callback;
        return;
    }
    m_busy = true;
    m_targetColour = requestedColour;
    m_targetGeneration = requested;
    m_targetDark = enable;
    Q_EMIT busyChanged();
    prepareColour(requestedColour, [this, requestedColour, requested, enable, callback](bool) {
        applyPrepared(requestedColour, requested, enable, callback);
    });
}

void Appearance::applyPrepared(const QString &requestedColour, const QString &requested, bool enable, const QJSValue &callback)
{
    const QString colour = requestedColour == QLatin1String("kernora") || !paletteFile(requestedColour).isEmpty() ? requestedColour : this->colour();
    const QString generation = requested == QLatin1String("md1") || requested == QLatin1String("md2") ? requested : QStringLiteral("md3");
    const bool colourChanges = colour != this->colour();
    const QString previousGeneration = this->generation();
    const bool generationChanges = generation != previousGeneration;
    const QString slug = colour == QLatin1String("kernora") ? QString() : QLatin1Char('-') + colour;
    const QString lower = slug + (generation == QLatin1String("md3") ? QString() : QLatin1Char('-') + generation);
    const QString upper = colourSuffix(colour) + (generation == QLatin1String("md3") ? QString() : generation.toUpper());
    const QString level = contrast();
    const QString contrastSuffix = generation != QLatin1String("md3") || level == QLatin1String("standard") ? QString()
        : level == QLatin1String("high")                                                                ? QStringLiteral("HighContrast")
                                                                                                         : QStringLiteral("MediumContrast");
    const QString contrastSlug = contrastSuffix.isEmpty() ? QString() : QLatin1Char('-') + contrastSuffix.toLower();
    const QString currentScheme =
        KConfigGroup(KSharedConfig::openConfig(QStringLiteral("kdeglobals")), QStringLiteral("General")).readEntry("ColorScheme", QString());
    const QString currentSuffix = currentScheme.contains(QLatin1String("HighContrast")) ? QStringLiteral("HighContrast")
        : currentScheme.contains(QLatin1String("MediumContrast"))                      ? QStringLiteral("MediumContrast")
                                                                                       : QString();
    const bool themesChange = generationChanges || colourChanges || currentSuffix != contrastSuffix;

    auto kernora = KSharedConfig::openConfig(QStringLiteral("kernorarc"));
    KConfigGroup style(kernora, QStringLiteral("Style"));
    style.writeEntry("generation", generation);
    style.writeEntry("colour", colour);
    kernora->sync();

    const QString kvantumFolder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Kvantum");
    QDir().mkpath(kvantumFolder);
    KConfig kvantum(kvantumFolder + QStringLiteral("/kvantum.kvconfig"), KConfig::SimpleConfig);
    KConfigGroup kvantumGeneral(&kvantum, QStringLiteral("General"));
    kvantumGeneral.writeEntry("theme", QString(QStringLiteral("Kernora") + upper));
    kvantum.sync();

    if (themesChange) {
        QDBusMessage gtk = QDBusMessage::createMethodCall(QStringLiteral("org.kde.GtkConfig"), QStringLiteral("/GtkConfig"),
                                                          QStringLiteral("org.kde.GtkConfig"), QStringLiteral("setGtkTheme"));
        gtk.setArguments({QString(QStringLiteral("Kernora") + upper)});
        QDBusConnection::sessionBus().send(gtk);
    }

    auto globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    KConfigGroup kde(globals, QStringLiteral("KDE"));
    if (themesChange) {
        kde.writeEntry("widgetStyle", enable ? QStringLiteral("kvantum") : QStringLiteral("kvantum-dark"), KConfig::Notify);
        globals->sync();
    }
    kde.writeEntry("widgetStyle", enable ? QStringLiteral("kvantum-dark") : QStringLiteral("kvantum"), KConfig::Notify);
    globals->sync();

    const QString previousFace = previousGeneration == QLatin1String("md3") ? QStringLiteral("Google Sans Flex") : QStringLiteral("Roboto");
    const QString face = generation == QLatin1String("md3") ? QStringLiteral("Google Sans Flex") : QStringLiteral("Roboto");
    if (face != previousFace) {
        const QList<std::pair<QString, QString>> fontKeys = {{QStringLiteral("General"), QStringLiteral("font")},
                                                             {QStringLiteral("General"), QStringLiteral("menuFont")},
                                                             {QStringLiteral("General"), QStringLiteral("toolBarFont")},
                                                             {QStringLiteral("General"), QStringLiteral("smallestReadableFont")},
                                                             {QStringLiteral("WM"), QStringLiteral("activeFont")}};
        for (const auto &[groupName, key] : fontKeys) {
            KConfigGroup group(globals, groupName);
            const QString value = group.readEntry(key, QString());
            if (value.startsWith(previousFace + QLatin1Char(','))) {
                group.writeEntry(key, QString(face + value.mid(previousFace.size())), KConfig::Notify);
            }
        }
        globals->sync();
        QDBusMessage fontsChanged = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"),
                                                               QStringLiteral("notifyChange"));
        fontsChanged.setArguments({1, 0});
        QDBusConnection::sessionBus().send(fontsChanged);
    }

    auto kwin = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    KConfigGroup decoration(kwin, QStringLiteral("org.kde.kdecoration2"));
    const bool pixelHeader = generation == QLatin1String("md3")
        && KPluginMetaData::findPluginById(QStringLiteral("org.kde.kdecoration3"), QStringLiteral("org.kernora.decoration")).isValid();
    decoration.writeEntry("library", pixelHeader ? QStringLiteral("org.kernora.decoration") : QStringLiteral("org.kde.kwin.aurorae"), KConfig::Notify);
    decoration.writeEntry("theme", QString(QStringLiteral("__aurorae__svg__kernora") + lower + (enable ? QString() : QStringLiteral("-light"))),
                          KConfig::Notify);
    KConfigGroup corners(kwin, QStringLiteral("Round-Corners"));
    corners.writeEntry("OutlineThickness", enable ? 1 : 0);
    corners.writeEntry("InactiveOutlineThickness", enable ? 1 : 0);
    kwin->sync();

    writeTerminalColours(colour, enable);

    QDBusMessage panels = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/PlasmaShell"),
                                                         QStringLiteral("org.kde.PlasmaShell"), QStringLiteral("evaluateScript"));
    panels.setArguments({QStringLiteral("panels().forEach(function (panel) { if (panel.widgets('org.kernora.datetime').length > 0) { return; } "
                                        "var square = panel.widgets('org.kernora.launcher').some(function (launcher) { launcher.currentConfigGroup = ['General']; "
                                        "return String(launcher.readConfig('panelShape')) !== 'round'; }); panel.floating = square ? false : %1; });")
                             .arg(generation == QLatin1String("md1") ? QStringLiteral("false") : QStringLiteral("true"))});
    QDBusConnection::sessionBus().send(panels);

    auto state = std::make_shared<Switch>();
    state->steps = {
        {QStringLiteral("plasma-apply-desktoptheme"), QStringLiteral("kernora") + lower + contrastSlug + (enable ? QString() : QStringLiteral("-light"))},
        {QStringLiteral("plasma-apply-colorscheme"), QStringLiteral("Kernora") + upper + contrastSuffix + (enable ? QStringLiteral("Dark") : QStringLiteral("Light"))},
    };
    if (colourChanges) {
        state->steps.append({QStringLiteral(KERNORA_LIBEXECDIR "/plasma-changeicons"),
                             colour == QLatin1String("kernora") ? QStringLiteral("Kernora") : QStringLiteral("Kernora-") + colour});
        state->icons = true;
    }
    state->callback = callback;
    if (generationChanges) {
        Q_EMIT generationChanged();
    }
    if (colourChanges) {
        Q_EMIT colourChanged();
        Q_EMIT customHueChanged();
    }
    runStep(state, 0);
}

void Appearance::runStep(const std::shared_ptr<Switch> &state, int index)
{
    if (index >= state->steps.size()) {
        QDBusConnection::sessionBus().send(
            QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")));
        QDBusMessage corners = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"),
                                                              QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
        corners.setArguments({QStringLiteral("kwin4_effect_shapecorners")});
        QDBusConnection::sessionBus().send(corners);
        if (state->icons) {
            QDBusMessage icons = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
            icons.setArguments({4, 0});
            QDBusConnection::sessionBus().send(icons);
            QDBusMessage loader = QDBusMessage::createSignal(QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
            loader.setArguments({0});
            QDBusConnection::sessionBus().send(loader);
        }
        QDBusMessage style = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
        style.setArguments({2, 0});
        QDBusConnection::sessionBus().send(style);
        m_busy = false;
        Q_EMIT darkChanged();
        if (state->callback.isCallable()) {
            QJSValue function = state->callback;
            function.call({QJSValue(state->ok)});
        }
        if (m_pending) {
            m_pending = false;
            const QJSValue pendingCallback = m_pendingCallback;
            m_pendingCallback = QJSValue();
            applyTheme(m_pendingColour, m_pendingGeneration, m_pendingDark, pendingCallback);
            return;
        }
        Q_EMIT busyChanged();
        return;
    }
    auto *process = new QProcess(this);
    auto done = [this, process, state, index](bool success) {
        if (!success) {
            state->ok = false;
        }
        process->deleteLater();
        runStep(state, index + 1);
    };
    connect(process, &QProcess::finished, this, [done](int code, QProcess::ExitStatus status) {
        done(code == 0 && status == QProcess::NormalExit);
    });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            done(false);
        }
    });
    process->start(state->steps.at(index).first, {state->steps.at(index).second});
}

QStringList Appearance::fontFamilies(bool monospace) const
{
    QStringList list;
    for (const QString &family : QFontDatabase::families()) {
        if (family.startsWith(QLatin1Char('.')) || QFontDatabase::isPrivateFamily(family)) {
            continue;
        }
        if (monospace && !QFontDatabase::isFixedPitch(family)) {
            continue;
        }
        if (!QFontDatabase::writingSystems(family).contains(QFontDatabase::Latin) || family.contains(QLatin1String("Emoji"))) {
            continue;
        }
        list.append(family);
    }
    list.removeDuplicates();
    return list;
}
