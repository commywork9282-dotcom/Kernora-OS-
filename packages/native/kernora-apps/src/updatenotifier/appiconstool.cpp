// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appicons.h"
#include "appiconsync.h"

#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QPainter>
#include <QPolygonF>
#include <QTemporaryDir>
#include <QTextStream>

#include <cmath>

namespace
{
const AppIcons::Palette TestPalette{QColor(0xff, 0xdb, 0xcc), QColor(0x7f, 0x2b, 0x00)};

QImage blank()
{
    QImage image(AppIcons::Size, AppIcons::Size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

QImage disc()
{
    QImage image = blank();
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0xd0, 0x20, 0x20));
    painter.drawEllipse(QRectF(28, 28, 200, 200));
    return image.convertToFormat(QImage::Format_ARGB32);
}

QImage tile()
{
    QImage image = blank();
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x20, 0x50, 0xd0));
    painter.drawRoundedRect(QRectF(18, 18, 220, 220), 40, 40);
    painter.setPen(QPen(Qt::white, 26, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(78, 78), QPointF(178, 178));
    painter.drawLine(QPointF(178, 78), QPointF(78, 178));
    return image.convertToFormat(QImage::Format_ARGB32);
}

QImage arrow()
{
    QImage image = blank();
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x30, 0x90, 0x40));
    painter.drawPolygon(QPolygonF({QPointF(128, 20), QPointF(236, 220), QPointF(128, 170), QPointF(20, 220)}));
    return image.convertToFormat(QImage::Format_ARGB32);
}

bool near(QRgb pixel, const QColor &colour, int tolerance)
{
    return std::abs(qRed(pixel) - colour.red()) <= tolerance && std::abs(qGreen(pixel) - colour.green()) <= tolerance
        && std::abs(qBlue(pixel) - colour.blue()) <= tolerance && qAlpha(pixel) > 240;
}

int count(const QImage &image, const QColor &colour)
{
    int found = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            found += near(image.pixel(x, y), colour, 24);
        }
    }
    return found;
}

int selfTest()
{
    QTextStream err(stderr);
    int failures = 0;
    const auto check = [&](bool ok, const char *what) {
        if (!ok) {
            err << "kernora-app-icons self-test: " << what << Qt::endl;
            ++failures;
        }
    };
    const int c = AppIcons::Size / 2;
    const qreal half = AppIcons::Size * 0.92 / 2;
    const int edge = c + qRound(half * 0.95);
    const int outside = c + qRound(half) + 4;

    for (const QString &key : AppIcons::shapeKeys()) {
        const AppIcons::Shape shape = AppIcons::shapeFromKey(key);
        const QRectF box = AppIcons::shapePath(shape, QRectF(0, 0, 100, 100)).boundingRect();
        check(AppIcons::shapeKey(shape) == key && std::abs(box.width() - 100) < 3 && std::abs(box.height() - 100) < 3 && box.left() > -3 && box.top() > -3,
              "a Pixel shape path does not fill its box");
    }
    check(AppIcons::shapeFromKey(QStringLiteral("nonsense")) == AppIcons::Shape::Circle, "an unknown shape is not a circle");

    check(AppIcons::plate(disc()) == AppIcons::Plate::Circle, "a disc is not seen as round");
    check(AppIcons::plate(tile()) == AppIcons::Plate::Square, "a rounded tile is not seen as a square");
    check(AppIcons::plate(arrow()) == AppIcons::Plate::Free, "an arrow is not seen as a free shape");

    const AppIcons::Layers legacy = AppIcons::wrap(arrow());
    check(legacy.kind == AppIcons::Kind::Legacy, "a free icon is not wrapped like a legacy icon");
    const QImage backed = AppIcons::standard(legacy, AppIcons::Shape::Circle);
    check(near(backed.pixel(edge, c), Qt::white, 4), "a legacy icon has no white backing");
    check(qAlpha(backed.pixel(outside, c)) < 30 && qAlpha(backed.pixel(1, 1)) == 0, "the backing is bigger than the shape");
    const int green = count(backed, QColor(0x30, 0x90, 0x40));
    check(green > 2000 && green < 6000, "a legacy icon is not at the legacy scale");
    const QRgb below = backed.pixel(c, c + qRound(half) + 3);
    check(qAlpha(below) > 0 && qAlpha(below) < 40 && qRed(below) == 0, "the icon has no soft shadow");

    const AppIcons::Layers round = AppIcons::wrap(disc());
    check(round.kind == AppIcons::Kind::Adaptive, "a flat disc is not made adaptive");
    const QImage filled = AppIcons::standard(round, AppIcons::Shape::Square);
    check(near(filled.pixel(c + qRound(half * 0.7), c + qRound(half * 0.7)), QColor(0xd0, 0x20, 0x20), 24), "an adaptive disc does not fill a square");
    check(count(filled, Qt::white) == 0, "an adaptive disc got a white backing");

    const QImage cookie = AppIcons::standard(AppIcons::wrap(tile()), AppIcons::Shape::SevenSidedCookie);
    check(near(cookie.pixel(c + qRound(half * 0.85), c), QColor(0x20, 0x50, 0xd0), 24), "a tile does not fill the cookie");
    check(count(cookie, Qt::white) > 1500, "a tile lost its glyph");

    const AppIcons::Palette palette = TestPalette;
    const QImage glyph = AppIcons::themed(AppIcons::wrap(tile()), AppIcons::Shape::Circle, palette);
    check(near(glyph.pixel(edge, c), palette.background, 4), "a themed tile has no themed background");
    check(count(glyph, palette.foreground) > 1500, "a themed tile lost its glyph");
    check(count(glyph, QColor(0x20, 0x50, 0xd0)) == 0, "a themed icon kept its own colours");

    const QImage negative = AppIcons::themed(legacy, AppIcons::Shape::Circle, palette);
    check(near(negative.pixel(edge, c), palette.foreground, 4), "a themed legacy icon is not filled like Pixel");
    check(count(negative, palette.background) > 1500, "a themed legacy icon lost its silhouette");

    AppIcons::Layers split{blank(), blank(), {}, AppIcons::Kind::Adaptive};
    split.background = QImage(AppIcons::LayerSize, AppIcons::LayerSize, QImage::Format_ARGB32_Premultiplied);
    split.background.fill(QColor(0x40, 0x40, 0x40));
    split.foreground = QImage(AppIcons::LayerSize, AppIcons::LayerSize, QImage::Format_ARGB32_Premultiplied);
    split.foreground.fill(Qt::transparent);
    {
        QPainter painter(&split.foreground);
        painter.fillRect(QRect(160, 160, 64, 64), QColor(0xc0, 0xc0, 0xc0));
    }
    const QImage mono = AppIcons::monochrome(split);
    const int monoSize = mono.width();
    check(monoSize == qRound(AppIcons::Size * 2 / 1.5), "the monochrome bitmap has the wrong size");
    check(mono.pixelColor(2, 2).alpha() == 0 && mono.pixelColor(monoSize / 2, monoSize / 2).alpha() == 255,
          "the monochrome factory does not stretch the contrast");

    if (QImageReader::supportedImageFormats().contains("svg")) {
        const QByteArray template_ =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"48\" height=\"48\" viewBox=\"0 0 48 48\">\n"
            "  <circle cx=\"24\" cy=\"24\" r=\"22\" fill=\"#ffdbcc\"/>\n"
            "  <g fill=\"#370e00\"><rect x=\"18\" y=\"18\" width=\"12\" height=\"12\"/></g>\n</svg>\n";
        const AppIcons::Layers own = AppIcons::own(template_);
        check(!own.isNull() && !own.monochrome.isNull(), "a Kernora app icon is not read as adaptive");
        if (!own.isNull()) {
            const QImage tonal = AppIcons::standard(own, AppIcons::Shape::Arch);
            check(near(tonal.pixel(c, c), QColor(0x37, 0x0e, 0x00), 8) && near(tonal.pixel(edge, c), QColor(0xff, 0xdb, 0xcc), 8),
                  "a Kernora app icon lost its tonal colours");
            const QImage minimal = AppIcons::themed(own, AppIcons::Shape::Arch, palette);
            check(near(minimal.pixel(c, c), palette.foreground, 8) && near(minimal.pixel(edge, c), palette.background, 8),
                  "a Kernora app icon is not themed from its glyph");
        }
        check(AppIcons::own("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"48\" height=\"48\"/>").isNull(),
              "a plain svg is read as a Kernora app icon");

        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("disc.svg")));
        file.open(QIODevice::WriteOnly);
        file.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"48\" height=\"48\"><circle cx=\"24\" cy=\"24\" r=\"20\" fill=\"#d02020\"/></svg>");
        file.close();
        const QImage loaded = AppIcons::load(file.fileName());
        check(loaded.size() == QSize(AppIcons::Size, AppIcons::Size) && AppIcons::plate(loaded) == AppIcons::Plate::Circle,
              "an svg icon does not load at full size");
    }

    const QByteArray svg = AppIcons::svg(backed);
    check(svg.contains("viewBox=\"0 0 48 48\"") && svg.contains("data:image/png;base64,"), "the svg wrapper is wrong");

    if (failures == 0) {
        QTextStream(stdout) << "kernora-app-icons self-test: OK" << Qt::endl;
    }
    return failures == 0 ? 0 : 1;
}
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (args.value(0) == QLatin1String("--self-test")) {
        return selfTest();
    }
    if (args.value(0) == QLatin1String("sync")) {
        if (!AppIconSync::syncNow()) {
            return 0;
        }
        QTimer::singleShot(3000, &app, &QCoreApplication::quit);
        return app.exec();
    }
    if (args.value(0) == QLatin1String("render") && args.size() >= 3) {
        const int shapeAt = args.indexOf(QLatin1String("--shape"));
        const AppIcons::Shape shape = AppIcons::shapeFromKey(shapeAt > 0 ? args.value(shapeAt + 1) : QString());
        AppIcons::Layers layers;
        QFile source(args.at(1));
        if (source.open(QIODevice::ReadOnly)) {
            layers = AppIcons::own(source.readAll());
        }
        if (layers.isNull()) {
            const QImage icon = AppIcons::load(args.at(1));
            if (icon.isNull()) {
                return 1;
            }
            layers = AppIcons::wrap(icon);
        }
        const QImage result = args.contains(QLatin1String("--themed")) ? AppIcons::themed(layers, shape, TestPalette) : AppIcons::standard(layers, shape);
        return result.save(args.at(2)) ? 0 : 1;
    }
    QTextStream(stderr) << "usage: kernora-app-icons sync | render <icon> <out.png> [--themed] [--shape KEY] | --self-test" << Qt::endl;
    return 2;
}
