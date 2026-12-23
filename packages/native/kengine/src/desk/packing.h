// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QRectF>

namespace desk
{
struct Surroundings {
    QRectF room;
    QList<QRectF> others;
};

namespace Packing
{
QRectF centred(const QRectF &frame, const Surroundings &around);
QRectF pushedLeft(const QRectF &frame, const Surroundings &around);
QRectF pushedRight(const QRectF &frame, const Surroundings &around);
QRectF pushedUp(const QRectF &frame, const Surroundings &around);
QRectF pushedDown(const QRectF &frame, const Surroundings &around);
QRectF grownAcross(const QRectF &frame, const Surroundings &around);
QRectF grownAlong(const QRectF &frame, const Surroundings &around);
QRectF shrunkAcross(const QRectF &frame, const Surroundings &around);
QRectF shrunkAlong(const QRectF &frame, const Surroundings &around);
}
}
