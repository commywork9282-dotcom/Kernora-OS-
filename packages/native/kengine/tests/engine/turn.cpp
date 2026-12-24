// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "turn.h"

#include <algorithm>
#include <vector>

using namespace kengine;

static std::vector<int> quarterLeft(const std::vector<int> &picture, Extent size)
{
    std::vector<int> made;
    for (int x = size.width - 1; x >= 0; --x) {
        for (int y = 0; y < size.height; ++y) {
            made.push_back(picture[static_cast<size_t>(y * size.width + x)]);
        }
    }
    return made;
}

static std::vector<int> mirrored(std::vector<int> picture, Extent size)
{
    for (auto row = picture.begin(); row != picture.end(); row += size.width) {
        std::reverse(row, row + size.width);
    }
    return picture;
}

CASE("every turn is so many quarters to the left, the last four after a mirror")
{
    const Extent size{4, 3};
    std::vector<int> picture(12);
    for (int i = 0; i < 12; ++i) {
        picture[static_cast<size_t>(i)] = i;
    }
    for (uint32_t kind = 0; kind < turns; ++kind) {
        const Turn turn{kind};
        std::vector<int> wanted = kind >= 4 ? mirrored(picture, size) : picture;
        Extent extent = size;
        for (uint32_t i = 0; i < kind % 4; ++i) {
            wanted = quarterLeft(wanted, extent);
            extent = {extent.height, extent.width};
        }
        CHECK(turned(size, turn) == extent);
        CHECK(turned(extent, undone(turn)) == size);
        CHECK(sideways(turn) == (extent != size));
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                const Box pixel{x, y, x + 1, y + 1};
                const Box there = turned(pixel, size, turn);
                CHECK(there.right == there.left + 1 && there.bottom == there.top + 1);
                CHECK(there.left >= 0 && there.top >= 0 && there.right <= extent.width && there.bottom <= extent.height);
                CHECK(wanted[static_cast<size_t>(there.top * extent.width + there.left)] == y * size.width + x);
                CHECK(turned(there, extent, undone(turn)) == pixel);
                const Point middle{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
                const Point point = turned(middle, {4, 3}, turn);
                CHECK(point.x == static_cast<float>(there.left) + 0.5f && point.y == static_cast<float>(there.top) + 0.5f);
            }
        }
    }
}

CASE("a turned region covers the same pixels")
{
    Region region(Box{1, 2, 40, 9});
    region.add(Box{60, 50, 70, 80});
    const Region moved = turned(region, {100, 80}, Turn::Quarter);
    CHECK(moved.area() == region.area());
    CHECK(moved.contains(2, 98) && !moved.contains(1, 98) && !moved.contains(2, 99) && moved.contains(79, 30) && !moved.contains(79, 29));
    CHECK(turned(Region(), {100, 80}, Turn::Half).empty());
}

CASE("the names are those KWin stores")
{
    CHECK(nameOf(Turn::None) == "Normal" && nameOf(Turn::Quarter) == "Rotated90" && nameOf(Turn::Half) == "Rotated180" && nameOf(Turn::ThreeQuarters) == "Rotated270");
    CHECK(nameOf(Turn::Mirrored) == "Flipped" && nameOf(Turn::MirroredThreeQuarters) == "Flipped270");
    for (uint32_t kind = 0; kind < turns; ++kind) {
        CHECK(turnNamed(nameOf(Turn{kind})) == Turn{kind});
    }
    CHECK(!turnNamed("") && !turnNamed("rotated90"));
}

CHECK_MAIN
