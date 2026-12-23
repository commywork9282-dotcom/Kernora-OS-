// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "pictures.h"
#include "window_icon.h"

#include <QDataStream>
#include <QGuiApplication>
#include <QPixmap>

namespace
{
QImage plain(int width, int height, uint32_t point)
{
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(point);
    return image;
}

QList<int> widths(const desk::WindowIcon &icon)
{
    QList<int> all;
    for (const QImage &part : icon.parts) {
        all.append(part.width());
    }
    return all;
}
}

CASE("Qt reads the packed icon of a window back to the point")
{
    const std::vector<bridge::PictureSize> sizes{{256, 90, 1}, {5, 7, 1}, {1, 1, 1}};
    std::vector<uint32_t> points;
    for (uint32_t at = 0; at < 256 * 90 + 35 + 1; ++at) {
        const uint32_t alpha = at % 256;
        const uint32_t light = alpha ? at * 7 % (alpha + 1) : 0;
        points.push_back(alpha << 24 | light << 16 | (alpha - light) << 8 | alpha / 2);
    }
    const bridge::Pictures pictures{bridge::sealedMemory(std::as_bytes(std::span(points))), sizes};
    const std::vector<std::byte> packed = bridge::packedIcon(pictures);
    QDataStream stream(QByteArray(reinterpret_cast<const char *>(packed.data()), static_cast<qsizetype>(packed.size())));
    QIcon icon;
    stream >> icon;
    CHECK(stream.status() == QDataStream::Ok && stream.atEnd() && !icon.isNull() && icon.name().isEmpty());
    CHECK(icon.availableSizes() == (QList<QSize>{{256, 90}, {5, 7}, {1, 1}}));
    size_t at = 0;
    for (const auto &size : sizes) {
        const QImage image = icon.pixmap(QSize(static_cast<int>(size.width), static_cast<int>(size.height)), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        CHECK(image.width() == static_cast<int>(size.width) && image.height() == static_cast<int>(size.height));
        bool same = true;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                same = same && reinterpret_cast<const uint32_t *>(image.constScanLine(y))[x] == points[at++];
            }
        }
        CHECK(same);
    }
}

CASE("nothing is packed as an empty icon")
{
    const std::vector<std::byte> packed = bridge::packedIcon({});
    QDataStream stream(QByteArray(reinterpret_cast<const char *>(packed.data()), static_cast<qsizetype>(packed.size())));
    QIcon icon(QPixmap::fromImage(plain(4, 4, 0xffffffff)));
    stream >> icon;
    CHECK(stream.status() == QDataStream::Ok && icon.isNull());
}

CASE("an X11 icon has the sizes KWin gives it")
{
    const QList<QImage> given{plain(256, 256, 0xff0000ff), plain(24, 24, 0xff00ff00), plain(48, 48, 0xffff0000), plain(100, 100, 0xffffffff)};
    CHECK(widths(desk::WindowIcon::ofX11(given, 1)) == (QList<int>{16, 32, 48, 100, 256}));
    CHECK(widths(desk::WindowIcon::ofX11(given, 1.05)) == (QList<int>{16, 33, 100, 256}));
    CHECK(widths(desk::WindowIcon::ofX11({plain(20, 20, 0xffffffff)}, 1)) == (QList<int>{16, 32, 20}));
    const desk::WindowIcon icon = desk::WindowIcon::ofX11(given, 1);
    CHECK(icon.parts[0].pixel(8, 8) == 0xff00ff00 && icon.parts[1].pixel(8, 8) == 0xffff0000 && icon.parts[2].pixel(8, 8) == 0xffff0000);
    CHECK(desk::WindowIcon::ofX11({}, 1).icon.isNull());
}

CASE("pictures of a Wayland window keep their size and scale")
{
    QImage fine = plain(96, 96, 0xffff0000);
    fine.setDevicePixelRatio(2);
    const desk::WindowIcon icon = desk::WindowIcon::ofPictures({plain(48, 48, 0xff0000ff), fine, plain(48, 48, 0xff00ff00)});
    CHECK(widths(icon) == (QList<int>{48, 96}) && icon.parts[0].pixel(1, 1) == 0xff00ff00 && icon.parts[1].devicePixelRatio() == 2);
    CHECK(icon.name.isEmpty() && icon.icon.pixmap(QSize(48, 48), 2.0).toImage().pixel(1, 1) == 0xffff0000);
}

CASE("the nearest picture is the smallest that is large enough, else the largest")
{
    const std::vector<bridge::PictureSize> sizes{{64, 64, 1}, {16, 16, 1}, {32, 32, 1}, {64, 64, 1}, {48, 40, 1}};
    CHECK(bridge::largestOf(sizes) == 3);
    CHECK(bridge::nearestTo(sizes, 16, 16) == 1 && bridge::nearestTo(sizes, 17, 17) == 2 && bridge::nearestTo(sizes, 40, 40) == 4);
    CHECK(bridge::nearestTo(sizes, 48, 48) == 3 && bridge::nearestTo(sizes, 500, 500) == 3);
}

int main(int count, char **words)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    const QGuiApplication application(count, words);
    return check::run(count, words);
}
