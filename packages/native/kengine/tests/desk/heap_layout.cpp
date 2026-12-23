// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"

#include "heap_layout.h"

#include <cmath>

namespace
{
bool same(const QList<QRectF> &found, const QList<QRectF> &wanted)
{
    if (found.size() != wanted.size()) {
        return false;
    }
    const auto near = [](qreal a, qreal b) {
        return std::abs(a - b) < 0.001;
    };
    for (qsizetype at = 0; at < found.size(); ++at) {
        const QRectF &a = found[at], &b = wanted[at];
        if (!near(a.x(), b.x()) || !near(a.y(), b.y()) || !near(a.width(), b.width()) || !near(a.height(), b.height())) {
            return false;
        }
    }
    return true;
}

const QList<QRectF> five{{0, 0, 800, 600}, {100, 50, 640, 480}, {900, 300, 300, 700}, {500, 500, 1000, 400}, {50, 700, 400, 300}};
}

CASE("nothing to place gives nothing")
{
    CHECK(desk::arrangeHeap({400, 300}, {}, {}).isEmpty());
}

CASE("a window that fits is centred and not enlarged")
{
    CHECK(same(desk::arrangeHeap({400, 300}, {{10, 20, 200, 100}}, {}), {{100, 100, 200, 100}}));
}

CASE("rows follow the height at which the windows stand")
{
    CHECK(same(desk::arrangeHeap({400, 300}, {{0, 0, 200, 100}, {200, 0, 200, 100}}, {}), {{100, 26.3333, 200, 100}, {100, 173.6667, 200, 100}}));
    CHECK(same(desk::arrangeHeap({400, 300}, {{200, 150, 200, 100}, {0, 0, 200, 100}}, {}), {{100, 173.6667, 200, 100}, {100, 26.3333, 200, 100}}));
}

CASE("many windows shrink together, in rows or in columns")
{
    CHECK(same(desk::arrangeHeap({1440, 900}, five, {}),
               {{49.4601, 425.3698, 532.5444, 399.4083},
                {673.4024, 465.3107, 426.0355, 319.5266},
                {1190.8358, 392.0858, 199.7041, 465.9763},
                {618.9497, 41.9379, 665.6805, 266.2722},
                {155.3698, 75.2219, 266.2722, 199.7041}}));
    desk::HeapShape columns;
    columns.columns = true;
    CHECK(same(desk::arrangeHeap({900, 1440}, five, columns),
               {{441.9133, 407.2357, 380.5497, 285.4123},
                {29.9683, 218.1501, 304.4397, 228.3298},
                {110.8351, 596.3214, 142.7061, 332.9810},
                {394.3446, 842.4894, 475.6871, 190.2748},
                {87.0507, 1079.1438, 190.2748, 142.7061}}));
}

CASE("a speck and a ribbon keep a size that can be seen")
{
    CHECK(same(desk::arrangeHeap({100, 100}, {{0, 0, 1, 1}, {5, 5, 4000, 20}}, {}), {{1.5801, 48.3070, 3.3860, 3.3860}, {8.1264, 47.7427, 90.2935, 4.5147}}));
}

CHECK_MAIN
