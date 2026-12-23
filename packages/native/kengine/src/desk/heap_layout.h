// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QMarginsF>
#include <QRectF>

namespace desk
{
struct HeapShape {
    bool columns = false;
    qreal tolerance = 0.2;
    qreal fill = 0.8;
    QMarginsF margins{0.07, 0.07, 0.07, 0.07};
    qreal least = 0.15;
    qreal gap = 1.5;
    qreal most = 1;
};

QList<QRectF> arrangeHeap(const QSizeF &room, const QList<QRectF> &windows, const HeapShape &shape);
}
