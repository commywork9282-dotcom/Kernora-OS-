// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "heap_layout.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <numeric>
#include <vector>

namespace desk
{
namespace
{
struct Tile {
    QSizeF size;
    QPointF centre;
};

struct Strip {
    std::vector<size_t> tiles;
    qreal length = 0;
    qreal depth = 0;
};

struct Pack {
    std::vector<Strip> strips;
    qreal length = 0;
    qreal depth = 0;

    qreal steepness() const
    {
        return depth / length;
    }
    qreal scaleFor(const QSizeF &room) const
    {
        return std::min(room.width() / length, room.height() / depth);
    }
};

class Packer
{
public:
    Packer(const std::vector<Tile> &tiles, qreal fill)
        : m_tiles(tiles)
        , m_order(tiles.size())
        , m_fill(fill)
    {
        std::iota(m_order.begin(), m_order.end(), size_t{0});
        std::ranges::stable_sort(m_order, {}, [&](size_t each) {
            return std::pair(tiles[each].size.height(), tiles[each].centre.y());
        });
        for (size_t each : m_order) {
            const qreal length = tiles[each].size.width();
            m_longest = std::max(m_longest, length);
            m_ends.push_back(m_ends.back() + length);
        }
    }

    Pack best(const QSizeF &room, qreal tolerance) const
    {
        const qreal wanted = room.height() / room.width();
        qreal low = m_longest / m_fill;
        qreal high = m_ends.back() / m_fill;
        Pack narrow = pack(low);
        if (narrow.steepness() <= wanted) {
            return narrow;
        }
        Pack wide = pack(high);
        if (wide.steepness() >= wanted) {
            return wide;
        }
        while (high / low > 1 + tolerance) {
            const qreal middle = std::sqrt(low * high);
            Pack next = pack(middle);
            if (next.steepness() > wanted) {
                low = middle;
                narrow = std::move(next);
            } else {
                high = next.length;
                wide = std::move(next);
            }
        }
        return narrow.scaleFor(room) > wide.scaleFor(room) ? narrow : wide;
    }

private:
    Pack pack(qreal most) const
    {
        const qreal ideal = most * m_fill;
        const auto cost = [&](size_t begin, size_t end) {
            const qreal length = m_ends[end] - m_ends[begin];
            const qreal off = length - ideal;
            const qreal unit = length < ideal ? ideal : most - ideal;
            const qreal weight = length < ideal ? 1 : static_cast<qreal>(m_ends.size());
            return weight * off * off / unit / unit;
        };
        const size_t count = m_order.size();
        std::vector<qreal> least(count + 1, 0);
        std::vector<size_t> start(count + 1, 0);
        const auto total = [&](size_t begin, size_t end) {
            return least[begin] + cost(begin, end);
        };
        const auto neverBest = [&](size_t before, size_t each, size_t after) {
            if (total(before, count) <= total(each, count)) {
                return true;
            }
            size_t worse = after;
            size_t better = count;
            while (better - worse > 1) {
                const size_t middle = (worse + better) / 2;
                (total(before, middle) <= total(each, middle) ? worse : better) = middle;
            }
            return total(after, better) <= total(each, better);
        };
        std::deque<size_t> starts{0};
        for (size_t end = 1; end < count; ++end) {
            start[end] = starts.front();
            least[end] = total(start[end], end);
            while (!starts.empty() && total(starts.size() > 1 ? starts[1] : end, end + 1) <= total(starts.front(), end + 1)) {
                starts.pop_front();
            }
            while (starts.size() > 1 && neverBest(starts[starts.size() - 2], starts.back(), end)) {
                starts.pop_back();
            }
            if (starts.empty() || total(end, count) < total(starts.back(), count)) {
                starts.push_back(end);
            }
        }
        start[count] = starts.front();

        Pack result;
        for (size_t end = count; end > 0; end = start[end]) {
            Strip strip;
            strip.tiles.assign(m_order.begin() + static_cast<ptrdiff_t>(start[end]), m_order.begin() + static_cast<ptrdiff_t>(end));
            qreal rest = most;
            for (size_t each : strip.tiles) {
                rest -= m_tiles[each].size.width();
            }
            strip.length = most - rest;
            strip.depth = m_tiles[m_order[end - 1]].size.height();
            result.length = std::max(result.length, strip.length);
            result.depth += strip.depth;
            result.strips.push_back(std::move(strip));
        }
        std::ranges::reverse(result.strips);
        return result;
    }

    const std::vector<Tile> &m_tiles;
    std::vector<size_t> m_order;
    std::vector<qreal> m_ends{0};
    qreal m_longest = 0;
    qreal m_fill;
};

qreal share(qreal rest, size_t count, qreal most)
{
    return std::min(most, rest / static_cast<qreal>(count + 1));
}

qreal lead(qreal rest, size_t count, qreal gap)
{
    return (rest - gap * static_cast<qreal>(count - 1)) / 2;
}

QList<QRectF> spread(const QSizeF &room, const std::vector<Tile> &tiles, const Pack &pack, const QMarginsF &margins, const HeapShape &shape)
{
    const qreal scale = std::min(pack.scaleFor(room), shape.most);
    const QMarginsF inner = margins * scale;
    const qreal restDown = room.height() - pack.depth * scale;
    const qreal gapDown = share(restDown, pack.strips.size(), shape.gap * (inner.top() + inner.bottom()));
    qreal y = lead(restDown, pack.strips.size(), gapDown);
    QList<QRectF> places(static_cast<qsizetype>(tiles.size()));
    for (const Strip &strip : pack.strips) {
        const qreal rest = room.width() - strip.length * scale;
        const qreal gap = share(rest, strip.tiles.size(), shape.gap * (inner.left() + inner.right()));
        qreal x = lead(rest, strip.tiles.size(), gap);
        std::vector<size_t> row = strip.tiles;
        std::ranges::stable_sort(row, {}, [&](size_t each) {
            return tiles[each].centre.x();
        });
        for (size_t each : row) {
            const QSizeF size = tiles[each].size * scale;
            const qreal down = (strip.depth - tiles[each].size.height()) * scale / 2;
            places[static_cast<qsizetype>(each)] = QRectF(QPointF(x, y + down), size).marginsRemoved(inner);
            x += size.width() + gap;
        }
        y += strip.depth * scale + gapDown;
    }
    return places;
}

QRectF turned(const QRectF &rect)
{
    return {rect.y(), rect.x(), rect.height(), rect.width()};
}
}

QList<QRectF> arrangeHeap(const QSizeF &room, const QList<QRectF> &windows, const HeapShape &shape)
{
    const qreal side = std::min(room.width(), room.height());
    if (windows.isEmpty() || !(side > 0)) {
        return windows;
    }
    const QSizeF space = shape.columns ? room.transposed() : room;
    QMarginsF margins = shape.margins * side;
    if (shape.columns) {
        margins = {margins.top(), margins.left(), margins.bottom(), margins.right()};
    }
    const qreal least = shape.least * side;
    std::vector<Tile> tiles;
    tiles.reserve(static_cast<size_t>(windows.size()));
    for (const QRectF &window : windows) {
        const QRectF natural = shape.columns ? turned(window) : window;
        const QSizeF size(std::clamp(natural.width(), least, 4 * space.width()), std::clamp(natural.height(), least, 4 * space.height()));
        tiles.push_back({size.grownBy(margins), natural.center()});
    }
    QList<QRectF> places = spread(space, tiles, Packer(tiles, shape.fill).best(space, shape.tolerance), margins, shape);
    if (shape.columns) {
        std::ranges::transform(places, places.begin(), turned);
    }
    return places;
}
}
