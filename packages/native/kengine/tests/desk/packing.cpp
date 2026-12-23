// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"

#include "packing.h"

#include <QRectF>

namespace
{
desk::Surroundings around(const QRectF &room, const QList<QRectF> &others = {})
{
    return desk::Surroundings{room, others};
}
}

CASE("centred in empty room cuts to whole units")
{
    const QRectF room(0, 0, 100, 100);
    const QRectF frame(10, 20, 30, 40);
    CHECK(desk::Packing::centred(frame, around(room)) == QRectF(35, 30, 30, 40));
    CHECK(desk::Packing::centred(QRectF(0, 0, 21, 21), around(room)) == QRectF(39, 39, 21, 21));
}

CASE("push in empty room")
{
    const QRectF room(0, 0, 100, 100);
    const QRectF frame(10.5, 20.5, 30, 40);
    const auto s = around(room);
    CHECK(desk::Packing::pushedLeft(frame, s) == QRectF(0, 20, 30, 40));
    CHECK(desk::Packing::pushedRight(frame, s) == QRectF(70, 20, 30, 40));
    CHECK(desk::Packing::pushedUp(frame, s) == QRectF(10, 0, 30, 40));
    CHECK(desk::Packing::pushedDown(frame, s) == QRectF(10, 60, 30, 40));
}

CASE("push stops at the nearest window that is in the way")
{
    const QRectF room(0, 0, 400, 400);
    const QRectF frame(150, 150, 50, 50);
    const auto s = around(room, {{20, 100, 30, 51}, {60, 199, 40, 20}, {110, 100, 30, 50}, {300, 160, 20, 20}, {250, 140, 20, 20}, {210, 200, 20, 20},
                                 {100, 40, 51, 30}, {199, 90, 20, 30}, {100, 122, 50, 20}, {160, 330, 20, 20}, {170, 280, 20, 20}, {200, 230, 20, 20}});
    CHECK(desk::Packing::pushedLeft(frame, s) == QRectF(100, 150, 50, 50));
    CHECK(desk::Packing::pushedRight(frame, s) == QRectF(200, 150, 50, 50));
    CHECK(desk::Packing::pushedUp(frame, s) == QRectF(150, 120, 50, 50));
    CHECK(desk::Packing::pushedDown(frame, s) == QRectF(150, 230, 50, 50));
}

CASE("a window at the edge stays there")
{
    const auto s = around(QRectF(0, 30, 400, 370));
    CHECK(desk::Packing::pushedLeft({0, 100, 50, 50}, s) == QRectF(0, 100, 50, 50));
    CHECK(desk::Packing::pushedRight({350, 100, 50, 50}, s) == QRectF(350, 100, 50, 50));
    CHECK(desk::Packing::pushedUp({100, 30, 50, 50}, s) == QRectF(100, 30, 50, 50));
    CHECK(desk::Packing::pushedDown({100, 350, 50, 50}, s) == QRectF(100, 350, 50, 50));
    CHECK(desk::Packing::grownAcross({350, 100, 50, 50}, s) == QRectF(350, 100, 50, 50));
}

CASE("grow reaches next edge and keeps fractional parts")
{
    const QRectF room(0, 0, 200, 200);
    const QRectF frame(10.5, 20, 20, 20);
    const auto s = around(room, {QRectF(80, 39, 10, 10)});
    CHECK(desk::Packing::grownAcross(frame, s) == QRectF(10.5, 20, 69.5, 20));
    const auto t = around(room, {QRectF(15, 80, 10, 10)});
    CHECK(desk::Packing::grownAlong(frame, t) == QRectF(10.5, 20, 20, 60));
    const auto u = around(room, {QRectF(80, 39, 10, 10), QRectF(100, 40, 10, 10)});
    CHECK(desk::Packing::grownAcross(frame, u) == QRectF(10.5, 20, 69.5, 20));
}

CASE("shrink comes back to next edge and keeps fractional parts")
{
    const QRectF room(0, 0, 100, 100);
    const QRectF frame(10.5, 20.5, 80, 70);
    const auto s = around(room, {QRectF(50, 70, 10, 10)});
    CHECK(desk::Packing::shrunkAcross(frame, s) == QRectF(10.5, 20.5, 39.5, 70));
    const auto t = around(room, {QRectF(85, 50, 10, 10)});
    CHECK(desk::Packing::shrunkAlong(frame, t) == QRectF(10.5, 20.5, 80, 29.5));
}

CASE("shrink to 20 or less changes nothing")
{
    const QRectF room(0, 0, 100, 100);
    const QRectF frame(10, 10, 20, 20);
    const auto s = around(room, {QRectF(5, 10, 10, 10)});
    const auto t = around(room, {QRectF(10, 5, 10, 10)});
    CHECK(desk::Packing::shrunkAcross(frame, s) == frame);
    CHECK(desk::Packing::shrunkAlong(frame, t) == frame);
    const QRectF narrow(10, 10, 22, 22);
    const auto u = around(room, {QRectF(29, 10, 10, 10)});
    CHECK(desk::Packing::shrunkAcross(narrow, u) == narrow);
}

CHECK_MAIN
