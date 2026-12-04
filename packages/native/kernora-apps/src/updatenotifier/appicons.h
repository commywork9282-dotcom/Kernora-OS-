// SPDX-FileCopyrightText: 2022-2025 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QString>
#include <QStringList>

namespace AppIcons
{
enum class Shape {
    Circle,
    Square,
    FourSidedCookie,
    SevenSidedCookie,
    Arch,
};

enum class Plate {
    Circle,
    Square,
    Free,
};

enum class Kind {
    Adaptive,
    Legacy,
};

struct Palette {
    QColor background;
    QColor foreground;
};

struct Layers {
    QImage background;
    QImage foreground;
    QImage monochrome;
    Kind kind = Kind::Legacy;

    bool isNull() const
    {
        return background.isNull();
    }
};

inline constexpr int Size = 256;
inline constexpr int LayerSize = 384;

QStringList shapeKeys();
Shape shapeFromKey(const QString &key);
QString shapeKey(Shape shape);
QPainterPath shapePath(Shape shape, const QRectF &rect);

QImage load(const QString &path);
Plate plate(const QImage &icon);
bool plateEdge(const QImage &icon, Plate &kind, QRect &box, QColor &colour);
Layers wrap(const QImage &icon);
Layers own(const QByteArray &svg);
QImage monochrome(const Layers &layers);
QImage standard(const Layers &layers, Shape shape);
QImage themed(const Layers &layers, Shape shape, const Palette &palette);
QByteArray svg(const QImage &icon);
}
