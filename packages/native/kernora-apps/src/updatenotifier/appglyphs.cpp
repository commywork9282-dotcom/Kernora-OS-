// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appglyphs.h"
#include "appicons.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <KConfig>
#include <KConfigGroup>

#include <algorithm>
#include <cmath>

namespace
{
struct Folder {
    QString path;
    int score;
};

QString userIcons()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons");
}

QStringList bases(bool system)
{
    QStringList found = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"), QStandardPaths::LocateDirectory);
    found.removeDuplicates();
    if (system) {
        found.removeAll(userIcons());
    }
    return found;
}

QString indexFile(const QString &theme)
{
    for (const QString &base : bases(false)) {
        const QString path = base + QLatin1Char('/') + theme + QStringLiteral("/index.theme");
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

QStringList chain(const QString &theme)
{
    QStringList order;
    QStringList queue{theme};
    while (!queue.isEmpty()) {
        const QString next = queue.takeFirst();
        if (next.isEmpty() || order.contains(next) || next == QLatin1String("hicolor")) {
            continue;
        }
        order << next;
        const QString index = indexFile(next);
        if (!index.isEmpty()) {
            queue << KConfig(index, KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("Inherits", QStringList());
        }
    }
    order << QStringLiteral("hicolor");
    return order;
}

QList<Folder> folders(const QString &theme)
{
    static QMutex lock;
    static QHash<QString, QList<Folder>> cache;
    QMutexLocker locker(&lock);
    const auto cached = cache.constFind(theme);
    if (cached != cache.constEnd()) {
        return *cached;
    }
    QList<Folder> list;
    const QString index = indexFile(theme);
    if (!index.isEmpty()) {
        KConfig config(index, KConfig::SimpleConfig);
        const KConfigGroup main = config.group(QStringLiteral("Icon Theme"));
        QStringList names = main.readEntry("Directories", QStringList()) + main.readEntry("ScaledDirectories", QStringList());
        names.removeDuplicates();
        for (const QString &name : std::as_const(names)) {
            const KConfigGroup group = config.group(name);
            const int size = group.readEntry("Size", 0) * std::max(1, group.readEntry("Scale", 1));
            const bool scalable = group.readEntry("Type", QString()) == QLatin1String("Scalable");
            const bool apps = name.contains(QLatin1String("apps"), Qt::CaseInsensitive);
            list << Folder{name, (apps ? 1000000 : 0) + (scalable ? 100000 : 0) + size};
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Folder &a, const Folder &b) {
        return a.score > b.score;
    });
    cache.insert(theme, list);
    return list;
}

QString locate(const QString &name, const QString &theme)
{
    QString best;
    int bestScore = -1;
    const QList<Folder> list = folders(theme);
    for (const QString &base : bases(theme.startsWith(QLatin1String("Kernora")))) {
        const QString root = base + QLatin1Char('/') + theme + QLatin1Char('/');
        if (!QFileInfo(root).isDir()) {
            continue;
        }
        for (const Folder &folder : list) {
            for (const QLatin1String suffix : {QLatin1String(".svg"), QLatin1String(".svgz"), QLatin1String(".png")}) {
                const int value = folder.score + (suffix == QLatin1String(".png") ? 0 : 50000);
                if (value <= bestScore) {
                    continue;
                }
                const QString path = root + folder.path + QLatin1Char('/') + name + suffix;
                if (QFileInfo::exists(path)) {
                    best = path;
                    bestScore = value;
                }
            }
        }
    }
    return best;
}

float smooth(float from, float to, float value)
{
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

QImage own(const QString &path, int size)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QRegularExpression root(QStringLiteral("<svg\\b[^>]*>"));
    const QRegularExpression disc(QStringLiteral("<circle cx=\"24\" cy=\"24\" r=\"22\" fill=\"#[0-9A-Fa-f]{6}\"\\s*/>"));
    const QRegularExpression frame(QStringLiteral("\\s(?:width|height|viewBox)=\"[^\"]*\""));
    QString text = QString::fromUtf8(file.readAll());
    const QRegularExpressionMatch opening = root.match(text);
    const QRegularExpressionMatch plate = disc.match(text);
    if (!opening.hasMatch() || !plate.hasMatch() || !opening.captured(0).contains(QLatin1String("viewBox=\"0 0 48 48\""))) {
        return {};
    }
    QString tag = opening.captured(0);
    tag.remove(frame);
    tag.insert(4, QStringLiteral(" width=\"%1\" height=\"%1\" viewBox=\"10 10 28 28\"").arg(size));
    text.replace(plate.capturedStart(0), plate.capturedLength(0), QString());
    text.replace(opening.capturedStart(0), opening.capturedLength(0), tag);
    QByteArray bytes = text.toUtf8();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    reader.setScaledSize(QSize(size, size));
    const QImage glyph = reader.read();
    return glyph.isNull() ? QImage() : glyph.convertToFormat(QImage::Format_Alpha8);
}

QImage derive(const QImage &icon)
{
    if (icon.isNull()) {
        return {};
    }
    const QImage source = icon.convertToFormat(QImage::Format_ARGB32);
    QImage mask(source.size(), QImage::Format_Alpha8);
    mask.fill(0);
    AppIcons::Plate kind = AppIcons::Plate::Free;
    QRect box;
    QColor edge;
    if (AppIcons::plateEdge(source, kind, box, edge)) {
        const qreal cx = box.x() + box.width() / 2.0;
        const qreal cy = box.y() + box.height() / 2.0;
        const qreal span = std::min(box.width(), box.height());
        for (int y = box.top(); y <= box.bottom(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
            uchar *out = mask.scanLine(y);
            for (int x = box.left(); x <= box.right(); ++x) {
                const bool inside = kind == AppIcons::Plate::Circle
                    ? std::hypot(x + 0.5 - cx, y + 0.5 - cy) < span / 2 * 0.9
                    : std::min({x - box.left(), y - box.top(), box.right() - x, box.bottom() - y}) > span * 0.06;
                if (!inside) {
                    continue;
                }
                const QRgb pixel = line[x];
                const float distance = std::sqrt(float(std::pow(qRed(pixel) - edge.red(), 2) + std::pow(qGreen(pixel) - edge.green(), 2)
                                                       + std::pow(qBlue(pixel) - edge.blue(), 2)));
                out[x] = uchar(std::lround(qAlpha(pixel) * smooth(40, 110, distance)));
            }
        }
        return mask;
    }
    double mean[3] = {0, 0, 0};
    int count = 0;
    for (int y = 0; y < source.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            if (qAlpha(line[x]) > 128) {
                mean[0] += qRed(line[x]);
                mean[1] += qGreen(line[x]);
                mean[2] += qBlue(line[x]);
                ++count;
            }
        }
    }
    if (count == 0) {
        return {};
    }
    for (double &channel : mean) {
        channel /= count;
    }
    double spread = 0;
    for (int y = 0; y < source.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            if (qAlpha(line[x]) > 128) {
                spread += std::sqrt(std::pow(qRed(line[x]) - mean[0], 2) + std::pow(qGreen(line[x]) - mean[1], 2) + std::pow(qBlue(line[x]) - mean[2], 2));
            }
        }
    }
    const bool flat = spread / count < 24;
    for (int y = 0; y < source.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        uchar *out = mask.scanLine(y);
        for (int x = 0; x < source.width(); ++x) {
            const QRgb pixel = line[x];
            if (flat) {
                out[x] = uchar(qAlpha(pixel));
                continue;
            }
            const int low = std::min({qRed(pixel), qGreen(pixel), qBlue(pixel)});
            const int high = std::max({qRed(pixel), qGreen(pixel), qBlue(pixel)});
            const float white = smooth(170, 225, low) * (1 - smooth(20, 60, high - low));
            out[x] = uchar(std::lround(qAlpha(pixel) * (1 - white)));
        }
    }
    return mask;
}

QImage fit(const QImage &mask, int size)
{
    if (mask.isNull()) {
        return {};
    }
    int left = mask.width();
    int top = mask.height();
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *line = mask.constScanLine(y);
        for (int x = 0; x < mask.width(); ++x) {
            if (line[x] > 40) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < 0) {
        return {};
    }
    const QRect content(QPoint(left, top), QPoint(right, bottom));
    int inner = qRound(size * 20.0 / 24);
    if ((size - inner) % 2) {
        --inner;
    }
    const qreal scale = qreal(inner) / std::max(content.width(), content.height());
    int width = std::max(1, qRound(content.width() * scale));
    int height = std::max(1, qRound(content.height() * scale));
    if ((size - width) % 2 && width > 1) {
        --width;
    }
    if ((size - height) % 2 && height > 1) {
        --height;
    }
    const QImage scaled = mask.copy(content)
                              .convertToFormat(QImage::Format_ARGB32_Premultiplied)
                              .scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage result(size, size, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    {
        QPainter painter(&result);
        painter.drawImage(QPoint((size - width) / 2, (size - height) / 2), scaled);
    }
    return result.convertToFormat(QImage::Format_Alpha8);
}

QImage symbolic(const QString &path, int size)
{
    return fit(AppIcons::load(path).convertToFormat(QImage::Format_Alpha8), size);
}
}

QString AppGlyphs::theme()
{
    return KConfig(QStringLiteral("kdeglobals")).group(QStringLiteral("Icons")).readEntry("Theme", QStringLiteral("Kernora"));
}

QImage AppGlyphs::find(const QString &icon, int size, const QString &theme)
{
    if (icon.isEmpty() || size <= 0) {
        return {};
    }
    QString path;
    if (icon.startsWith(QLatin1Char('/'))) {
        path = icon;
    } else if (icon.startsWith(QLatin1String("file:"))) {
        path = QUrl(icon).toLocalFile();
    }
    if (!path.isEmpty()) {
        return QFileInfo::exists(path) ? fit(derive(AppIcons::load(path)), size) : QImage();
    }
    QString name = icon;
    name.remove(QRegularExpression(QStringLiteral("\\.(png|svgz?|xpm)$")));
    const QStringList themes = chain(theme);
    const QString wanted = name.endsWith(QLatin1String("-symbolic")) ? name : name + QStringLiteral("-symbolic");
    for (const QString &item : themes) {
        path = locate(wanted, item);
        if (!path.isEmpty()) {
            const QImage glyph = symbolic(path, size);
            if (!glyph.isNull()) {
                return glyph;
            }
        }
    }
    for (const QString &item : themes) {
        path = locate(name, item);
        if (path.isEmpty()) {
            continue;
        }
        if (item.startsWith(QLatin1String("Kernora"))) {
            const QImage glyph = own(path, size);
            if (!glyph.isNull()) {
                return glyph;
            }
        }
        return fit(derive(AppIcons::load(path)), size);
    }
    for (const QLatin1String suffix : {QLatin1String(".svg"), QLatin1String(".png"), QLatin1String(".xpm")}) {
        path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("pixmaps/") + name + suffix);
        if (!path.isEmpty()) {
            return fit(derive(AppIcons::load(path)), size);
        }
    }
    return {};
}
