// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_icon.h"

#include "pictures.h"

#include <KDesktopFile>

#include <QFileInfo>
#include <QGuiApplication>
#include <QPixmap>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace desk
{
namespace
{
constexpr int largestSmooth = 32;

int themeSide(int side)
{
    constexpr std::array<std::pair<int, int>, 5> steps{{{24, 16}, {40, 32}, {56, 48}, {96, 64}, {192, 128}}};
    for (const auto &[below, chosen] : steps) {
        if (side < below) {
            return chosen;
        }
    }
    return 256;
}
}

QString iconOfProgram(const QString &app)
{
    if (app.isEmpty()) {
        return {};
    }
    const QString ending = QStringLiteral(".desktop");
    const auto locate = [](const QString &file) {
        if (QFileInfo(file).isAbsolute()) {
            return QFileInfo::exists(file) ? file : QString();
        }
        return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file);
    };
    QString path = locate(app + ending);
    if (path.isEmpty() && app.endsWith(ending)) {
        path = locate(app);
    }
    return path.isEmpty() ? QString() : KDesktopFile(path).readIcon();
}

WindowIcon WindowIcon::named(const QString &name)
{
    return {QIcon::fromTheme(name), name, {}};
}

WindowIcon WindowIcon::ofPictures(const QList<QImage> &pictures)
{
    WindowIcon all;
    for (const QImage &picture : pictures) {
        all.add(picture);
    }
    return all;
}

WindowIcon WindowIcon::ofX11(const QList<QImage> &pictures, qreal ratio)
{
    WindowIcon all;
    std::vector<bridge::PictureSize> sizes;
    for (const QImage &picture : pictures) {
        sizes.push_back({static_cast<uint32_t>(picture.width()), static_cast<uint32_t>(picture.height()), 1});
    }
    if (sizes.empty()) {
        return all;
    }
    for (const int side : bridge::iconSides) {
        const int wanted = static_cast<int>(side * ratio);
        const QImage &nearest = pictures.at(static_cast<qsizetype>(bridge::nearestTo(sizes, static_cast<uint32_t>(wanted), static_cast<uint32_t>(wanted))));
        const bool fits = side > largestSmooth || nearest.size() == QSize(wanted, wanted);
        all.add(fits ? nearest : nearest.scaled(wanted, wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    return all;
}

WindowIcon WindowIcon::ofClass(const QString &windowClass)
{
    WindowIcon all;
    const qreal ratio = qGuiApp->devicePixelRatio();
    for (const int side : {32, 16, 64, 128}) {
        const int wanted = static_cast<int>(side * ratio);
        QPixmap drawn;
        for (const QString &name : {windowClass.toLower(), QStringLiteral("xorg")}) {
            if (const QIcon icon = QIcon::fromTheme(name); drawn.isNull() && !icon.isNull()) {
                drawn = icon.pixmap(themeSide(wanted), themeSide(wanted));
            }
        }
        const QImage picture = drawn.toImage();
        all.add(picture.isNull() || side > largestSmooth ? picture : picture.scaled(wanted, wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    return all;
}

void WindowIcon::add(const QImage &picture)
{
    if (picture.isNull()) {
        return;
    }
    const auto same = std::ranges::find_if(parts, [&](const QImage &each) {
        return each.size() == picture.size() && each.devicePixelRatio() == picture.devicePixelRatio();
    });
    if (same == parts.end()) {
        parts.append(picture);
    } else {
        *same = picture;
    }
    icon.addPixmap(QPixmap::fromImage(picture));
}
}
