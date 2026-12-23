// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "packing.h"

#include <algorithm>

namespace desk
{
namespace Packing
{
namespace
{
constexpr qreal smallestWidth = 20;

bool overlapsY(const QRectF &a, const QRectF &b)
{
    return a.top() <= b.bottom() - 1 && a.bottom() - 1 >= b.top();
}

bool overlapsX(const QRectF &a, const QRectF &b)
{
    return a.left() <= b.right() - 1 && a.right() - 1 >= b.left();
}

QRectF cornered(const QRectF &frame, qreal left, qreal top)
{
    return QRectF(int(left), int(top), frame.width(), frame.height());
}

qreal offer(const QRectF &other, qreal (QRectF::*edge)() const, qreal minus)
{
    return (other.*edge)() - minus;
}

qreal nextBefore(qreal from, qreal side, bool horizontal, qreal (QRectF::*edge)() const, qreal minus, const QRectF &frame,
                 const Surroundings &around)
{
    if (from <= side) {
        return from;
    }
    qreal best = side;
    bool found = false;
    for (const QRectF &other : around.others) {
        if (!(horizontal ? overlapsY(frame, other) : overlapsX(frame, other))) {
            continue;
        }
        const qreal place = offer(other, edge, minus);
        if (place >= from || place <= side) {
            continue;
        }
        if (!found || place > best) {
            best = place;
            found = true;
        }
    }
    return best;
}

qreal nextAfter(qreal from, qreal far, bool horizontal, qreal (QRectF::*edge)() const, const QRectF &frame,
                 const Surroundings &around)
{
    if (from >= far) {
        return from;
    }
    qreal best = far;
    bool found = false;
    for (const QRectF &other : around.others) {
        if (!(horizontal ? overlapsY(frame, other) : overlapsX(frame, other))) {
            continue;
        }
        const qreal place = offer(other, edge, 0);
        if (place <= from || place >= far) {
            continue;
        }
        if (!found || place < best) {
            best = place;
            found = true;
        }
    }
    return best;
}
}

QRectF centred(const QRectF &frame, const Surroundings &around)
{
    const qreal left = around.room.left() + (around.room.width() - frame.width()) / 2;
    const qreal top = around.room.top() + (around.room.height() - frame.height()) / 2;
    return cornered(frame, left, top);
}

QRectF pushedLeft(const QRectF &frame, const Surroundings &around)
{
    const qreal left = nextBefore(frame.left(), around.room.left(), true, &QRectF::right, 0, frame, around);
    return cornered(frame, left, frame.top());
}

QRectF pushedRight(const QRectF &frame, const Surroundings &around)
{
    const qreal right = nextAfter(frame.right(), around.room.right(), true, &QRectF::left, frame, around);
    return cornered(frame, right - frame.width(), frame.top());
}

QRectF pushedUp(const QRectF &frame, const Surroundings &around)
{
    const qreal top = nextBefore(frame.top(), around.room.top(), false, &QRectF::bottom, 0, frame, around);
    return cornered(frame, frame.left(), top);
}

QRectF pushedDown(const QRectF &frame, const Surroundings &around)
{
    const qreal bottom = nextAfter(frame.bottom(), around.room.bottom(), false, &QRectF::top, frame, around);
    return cornered(frame, frame.left(), bottom - frame.height());
}

QRectF grownAcross(const QRectF &frame, const Surroundings &around)
{
    const qreal right = nextAfter(frame.right(), around.room.right(), true, &QRectF::left, frame, around);
    return QRectF(frame.left(), frame.top(), right - frame.left(), frame.height());
}

QRectF grownAlong(const QRectF &frame, const Surroundings &around)
{
    const qreal bottom = nextAfter(frame.bottom(), around.room.bottom(), false, &QRectF::top, frame, around);
    return QRectF(frame.left(), frame.top(), frame.width(), bottom - frame.top());
}

QRectF shrunkAcross(const QRectF &frame, const Surroundings &around)
{
    const qreal left = nextBefore(frame.right(), around.room.left(), true, &QRectF::left, 1, frame, around);
    const qreal right = left + 1;
    if (right == frame.right()) {
        return frame;
    }
    if (right - frame.left() <= smallestWidth) {
        return frame;
    }
    return QRectF(frame.left(), frame.top(), right - frame.left(), frame.height());
}

QRectF shrunkAlong(const QRectF &frame, const Surroundings &around)
{
    const qreal top = nextBefore(frame.bottom(), around.room.top(), false, &QRectF::top, 1, frame, around);
    const qreal bottom = top + 1;
    if (bottom == frame.bottom()) {
        return frame;
    }
    if (bottom - frame.top() <= smallestWidth) {
        return frame;
    }
    return QRectF(frame.left(), frame.top(), frame.width(), bottom - frame.top());
}
}
}
