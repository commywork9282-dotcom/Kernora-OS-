// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pulling.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace kengine
{
namespace
{
constexpr float maximisedHold = 16;
constexpr float widestPiece = 100;

struct Pull {
    float at;
    float nearest;

    bool to(float place, float line, float target, float zone, bool allowed)
    {
        const float away = std::abs(target - line);
        if (!allowed || away >= zone || away >= nearest) {
            return false;
        }
        nearest = away;
        at = place;
        return true;
    }
};

struct Line {
    float at;
    float nearest;

    void to(float target, bool allowed)
    {
        const float away = std::abs(target - at);
        if (allowed && away < nearest) {
            nearest = away;
            at = target;
        }
    }
};

Rect between(float left, float top, float right, float bottom)
{
    return {left, top, right - left, bottom - top};
}

std::vector<Rect> without(const Rect &whole, const std::vector<Rect> &holes)
{
    if (whole.empty()) {
        return {};
    }
    std::vector<float> steps{whole.y, whole.bottom()};
    for (const Rect &hole : holes) {
        for (const float step : {hole.y, hole.bottom()}) {
            if (step > whole.y && step < whole.bottom()) {
                steps.push_back(step);
            }
        }
    }
    std::ranges::sort(steps);
    steps.erase(std::ranges::unique(steps).begin(), steps.end());
    std::vector<Rect> free;
    for (size_t i = 0; i + 1 < steps.size(); ++i) {
        std::vector<std::pair<float, float>> taken;
        for (const Rect &hole : holes) {
            if (!hole.empty() && hole.y <= steps[i] && hole.bottom() >= steps[i + 1]) {
                taken.emplace_back(hole.x, hole.right());
            }
        }
        std::ranges::sort(taken);
        float from = whole.x;
        for (const auto &[left, right] : taken) {
            if (left > from) {
                free.push_back(between(from, steps[i], std::min(left, whole.right()), steps[i + 1]));
            }
            from = std::max(from, right);
            if (from >= whole.right()) {
                break;
            }
        }
        if (from < whole.right()) {
            free.push_back(between(from, steps[i], whole.right(), steps[i + 1]));
        }
    }
    return free;
}

std::vector<Rect> placesOfPiece(const Ground &ground, const Rect &window, uint32_t edges, Size piece)
{
    const Rect whole = ground.whole();
    const bool fromRight = edges & RightEdge;
    float left = whole.x;
    float right = whole.right() - piece.width;
    float bottom = whole.bottom();
    if (edges && edges != TopEdge) {
        bottom = std::min(bottom, window.bottom());
        right = std::min(whole.right(), window.right()) - piece.width;
        if (fromRight) {
            left = std::max(whole.x, window.x) + piece.width;
            right = whole.right();
        }
    }
    std::vector<Rect> holes = ground.struts;
    const std::vector<Rect> outside = without(whole, ground.screens);
    holes.insert(holes.end(), outside.begin(), outside.end());
    for (Rect &hole : holes) {
        hole = between(hole.x - (fromRight ? 0 : piece.width), hole.y - piece.height, hole.right() + (fromRight ? piece.width : 0), hole.bottom());
    }
    return without(between(left, whole.y, right, bottom - piece.height), holes);
}

Point nearestIn(const Rect &rect, Point point)
{
    return {std::clamp(point.x, rect.x, rect.right()), std::clamp(point.y, rect.y, rect.bottom())};
}
}

Rect Ground::whole() const
{
    Rect all;
    for (const Rect &screen : screens) {
        all = all.united(screen);
    }
    return all;
}

Rect Ground::work() const
{
    const Rect all = whole();
    float left = all.x;
    float top = all.y;
    float right = all.right();
    float bottom = all.bottom();
    for (const Rect &strut : struts) {
        if (strut.width >= strut.height) {
            (strut.y <= all.y ? top : bottom) = strut.y <= all.y ? std::max(top, strut.bottom()) : strut.bottom() >= all.bottom() ? std::min(bottom, strut.y) : bottom;
        } else {
            (strut.x <= all.x ? left : right) = strut.x <= all.x ? std::max(left, strut.right()) : strut.right() >= all.right() ? std::min(right, strut.x) : right;
        }
    }
    return between(left, top, right, bottom);
}

Point snappedMove(const Snapping &snapping, const Surroundings &around, const Rect &window, bool wide, bool high)
{
    const Rect &space = around.space;
    const bool loose = !snapping.onlyOverlapping;
    const auto zone = [&](bool filled, float length) {
        return filled ? std::max(snapping.screenZone + 2, length / maximisedHold) : snapping.screenZone;
    };
    const auto border = [loose](float from, float to, float least, float most, float reach) {
        Pull pull{from, most};
        if ((loose || from < least) && std::abs(least - from) < reach) {
            pull = {least, least - from};
        }
        const float past = to - most;
        if ((loose || past > 0) && std::abs(past) < reach && std::abs(past) < pull.nearest) {
            pull = {most - (to - from), past};
        }
        return pull;
    };
    const Rect &w = window;
    Pull across = border(w.x, w.right(), space.x, space.right(), zone(wide, space.width));
    Pull along = border(w.y, w.bottom(), space.y, space.bottom(), zone(high, space.height));
    const float reach = snapping.windowZone;
    for (const Rect &o : around.others) {
        if (reach <= 0) {
            break;
        }
        if (!wide && w.y <= o.bottom() && o.y <= w.bottom()) {
            across.to(o.right(), w.x, o.right(), reach, loose || w.x < o.right());
            across.to(o.x - w.width, w.right(), o.x, reach, loose || w.right() > o.x);
        }
        if (!high && w.x <= o.right() && o.x <= w.right()) {
            along.to(o.bottom(), w.y, o.bottom(), reach, loose || w.y < o.bottom());
            along.to(o.y - w.height, w.bottom(), o.y, reach, loose || w.bottom() > o.y);
        }
        if (!high && (across.at == o.right() || across.at + w.width == o.x)) {
            along.to(o.bottom() - w.height, w.bottom(), o.bottom(), reach, loose || w.bottom() > o.bottom());
            along.to(o.y, w.y, o.y, reach, loose || w.y < o.y);
        }
        if (!wide && (along.at == o.bottom() || along.at + w.height == o.y)) {
            across.to(o.right() - w.width, w.right(), o.right(), reach, loose || w.right() > o.right());
            across.to(o.x, w.x, o.x, reach, loose || w.x < o.x);
        }
    }
    const float middle = snapping.middleZone;
    const Point centred{space.x + (space.width - w.width) / 2, space.y + (space.height - w.height) / 2};
    const Point off{std::abs(centred.x - w.x), std::abs(centred.y - w.y)};
    if (off.x < middle && off.y < middle && off.x < across.nearest && off.y < along.nearest) {
        return centred;
    }
    if (middle > 0 && snapping.screenZone > 0) {
        if ((across.at == space.x || across.at == space.right() - w.width) && off.y < middle && off.y < along.nearest) {
            along.at = centred.y;
        } else if ((along.at <= space.y || along.at == space.bottom() - w.height) && off.x < middle && off.x < across.nearest) {
            across.at = centred.x;
        }
    }
    return {across.at, along.at};
}

Rect snappedPull(const Snapping &snapping, const Surroundings &around, const Rect &window, uint32_t edges)
{
    const Rect &space = around.space;
    const bool loose = !snapping.onlyOverlapping;
    Line left{window.x, snapping.screenZone};
    Line right{window.right(), snapping.screenZone};
    Line top{window.y, snapping.screenZone};
    Line bottom{window.bottom(), snapping.screenZone};
    const auto low = [loose](Line &line, float target, bool here) { line.to(target, here && (loose || line.at < target)); };
    const auto high = [loose](Line &line, float target, bool here) { line.to(target, here && (loose || line.at > target)); };
    low(left, space.x, edges & LeftEdge);
    high(right, space.right(), edges & RightEdge);
    low(top, space.y, edges & TopEdge);
    high(bottom, space.bottom(), edges & BottomEdge);
    for (Line *line : {&left, &right, &top, &bottom}) {
        line->nearest = snapping.windowZone;
    }
    for (const Rect &o : around.others) {
        const bool above = window.x <= o.right() && o.x <= window.right();
        low(top, o.bottom(), edges & TopEdge && above);
        high(bottom, o.y, edges & BottomEdge && above);
        const bool beside = top.at <= o.bottom() && o.y <= bottom.at;
        low(left, o.right(), edges & LeftEdge && beside);
        high(right, o.x, edges & RightEdge && beside);
        const bool sides = left.at == o.right() || right.at == o.x;
        low(top, o.y, edges & TopEdge && sides);
        high(bottom, o.bottom(), edges & BottomEdge && sides);
        const bool ends = top.at == o.bottom() || bottom.at == o.y;
        low(left, o.x, edges & LeftEdge && ends);
        high(right, o.right(), edges & RightEdge && ends);
    }
    return between(left.at, top.at, right.at, bottom.at);
}

bool astray(const Ground &ground, const Rect &window, const Borders &borders, bool pulled)
{
    const Rect work = ground.work();
    return window.right() < work.x + std::min(widestPiece + borders.right, window.width) || window.x > work.right() - std::min(widestPiece + borders.left, window.width)
        || window.y > work.bottom() - borders.top || window.y < work.y || (pulled && window.bottom() < work.y + borders.bottom);
}

std::optional<Point> reachableMove(const Ground &ground, const Rect &window, float bar)
{
    const Size piece{std::min(std::floor(window.width), widestPiece), bar};
    std::optional<Point> best;
    float least = 0;
    for (const Rect &place : placesOfPiece(ground, window, 0, piece)) {
        const Point near = nearestIn(between(place.x - window.width + piece.width, place.y, place.right(), place.bottom()), {window.x, window.y});
        const float away = std::hypot(near.x - window.x, near.y - window.y);
        if (!best || away < least) {
            best = near;
            least = away;
        }
    }
    return best;
}

std::optional<Rect> reachablePull(const Ground &ground, const Rect &window, uint32_t edges, float bar)
{
    if (edges == BottomEdge) {
        return between(window.x, window.y, window.right(), std::max(window.bottom(), window.y + bar));
    }
    const Size piece{edges == TopEdge ? std::min(std::floor(window.width), widestPiece) : widestPiece, bar};
    const Rect whole = ground.whole();
    const bool fromRight = edges & RightEdge;
    const Point corner{fromRight ? window.right() : window.x, window.y};
    std::optional<Point> best;
    float least = 0;
    for (const Rect &place : placesOfPiece(ground, window, edges, piece)) {
        const float left = fromRight ? place.x : edges == TopEdge ? place.x - window.width + piece.width : whole.x;
        const Point near = nearestIn(between(left, place.y, fromRight ? whole.right() : place.right(), place.bottom()), corner);
        const bool stuck = edges == TopEdge ? near.x != corner.x : !(edges & TopEdge) && near.y != corner.y;
        const float away = stuck ? std::numeric_limits<float>::max() : std::hypot(near.x - corner.x, near.y - corner.y);
        if (!best || away < least) {
            best = near;
            least = away;
        }
    }
    if (!best) {
        return std::nullopt;
    }
    return between(edges & LeftEdge ? best->x : window.x, edges & TopEdge ? best->y : window.y, fromRight ? best->x : window.right(), window.bottom());
}
}
