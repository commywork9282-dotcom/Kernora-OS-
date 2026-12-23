// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSvgRenderer>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace
{
constexpr int badUse = 64;
constexpr int cannotWrite = 74;
constexpr qsizetype mostFrames = 256;
constexpr int mostSide = 2048;
constexpr qint64 mostText = 1 << 20;

struct Drawing {
    QImage picture;
    QPointF hot;
    quint32 delay = 0;
};

std::vector<Drawing> draw(const QString &folder, double size, double scale)
{
    const QDir place(folder);
    QFile list(place.filePath(QStringLiteral("metadata.json")));
    if (!list.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonArray entries = QJsonDocument::fromJson(list.read(mostText)).array();
    if (entries.size() > mostFrames) {
        return {};
    }
    std::vector<Drawing> drawings;
    for (const QJsonValue &entry : entries) {
        const QString name = entry[QLatin1String("filename")].toString();
        const double nominal = entry[QLatin1String("nominal_size")].toDouble();
        const QJsonValue x = entry[QLatin1String("hotspot_x")];
        const QJsonValue y = entry[QLatin1String("hotspot_y")];
        if (name.isEmpty() || nominal <= 0 || !x.isDouble() || !y.isDouble()) {
            return {};
        }
        QSvgRenderer renderer(place.filePath(name));
        const double grown = size / nominal;
        const QSize whole = renderer.defaultSize() * grown;
        const QSize pixels = whole * scale;
        if (!renderer.isValid() || pixels.isEmpty() || pixels.width() > mostSide || pixels.height() > mostSide) {
            return {};
        }
        QImage picture(pixels, QImage::Format_ARGB32_Premultiplied);
        picture.setDevicePixelRatio(scale);
        picture.fill(Qt::transparent);
        QPainter painter(&picture);
        renderer.render(&painter, QRectF(QPointF(), whole));
        painter.end();
        const int delay = entry[QLatin1String("delay")].toInt();
        drawings.push_back({std::move(picture), {x.toDouble() * grown, y.toDouble() * grown}, static_cast<quint32>(std::max(delay, 0))});
    }
    return drawings;
}

template<typename Value>
bool put(const Value &value)
{
    return std::fwrite(&value, sizeof(value), 1, stdout) == 1;
}

bool send(const std::vector<Drawing> &drawings)
{
    bool sent = put(static_cast<quint32>(drawings.size()));
    for (const Drawing &drawing : drawings) {
        const QImage &picture = drawing.picture;
        const auto width = static_cast<quint32>(picture.width());
        const auto height = static_cast<quint32>(picture.height());
        sent = sent && put(width) && put(height) && put(static_cast<float>(drawing.hot.x())) && put(static_cast<float>(drawing.hot.y())) && put(drawing.delay);
        for (int row = 0; sent && row < picture.height(); ++row) {
            sent = std::fwrite(picture.constScanLine(row), 4, width, stdout) == width;
        }
    }
    return sent;
}
}

int main(int count, char **words)
{
    const QCoreApplication app(count, words);
    const QStringList arguments = QCoreApplication::arguments();
    const double size = arguments.value(1).toDouble();
    const double scale = arguments.value(2).toDouble();
    if (!(size > 0 && size <= mostSide && scale > 0 && scale <= 64)) {
        return badUse;
    }
    for (const QString &folder : arguments.mid(3)) {
        if (!send(draw(folder, size, scale))) {
            return cannotWrite;
        }
    }
    return std::fflush(stdout) == 0 ? 0 : cannotWrite;
}
