// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "damage.h"

#include <utility>

using namespace kengine;

static constexpr Sheet page{400, 300, {0, 0, 0, 1}, {1, 1, 1}};
static constexpr Box all{0, 0, 400, 300};

struct Plain : Buffer {
    uint64_t turn = 0;

    uint32_t width() const override
    {
        return 10;
    }
    uint32_t height() const override
    {
        return 10;
    }
    uint64_t revision() const override
    {
        return turn;
    }
};

static Item tile(LayerId layer, Rect rect)
{
    Item item;
    item.layer = layer;
    item.rect = rect;
    item.color = {1, 1, 1, 1};
    return item;
}

static Box seen(const Rect &rect)
{
    return {int(rect.x) - 1, int(rect.y) - 1, int(rect.right()) + 2, int(rect.bottom()) + 2};
}

static bool is(const Region &region, std::initializer_list<Box> boxes)
{
    Region wanted;
    for (const Box &box : boxes) {
        wanted.add(box);
    }
    return region.boxes() == wanted.boxes();
}

static Frame three()
{
    Frame frame;
    frame.items = {tile(1, {0, 0, 400, 300}), tile(2, {40, 40, 100, 80}), tile(3, {200, 100, 60, 60})};
    return frame;
}

CASE("the first picture is drawn whole and a picture that stays costs nothing")
{
    Damage damage;
    Frame frame = three();
    CHECK(is(damage.next(frame, page, 1), {all}));
    CHECK(damage.next(frame, page, 1).empty());
    CHECK(damage.next(frame, page, 0).boxes() == Region(all).boxes());
    CHECK(damage.next(frame, page, 3).empty());
}

CASE("something that moves is drawn where it was and where it is")
{
    Damage damage;
    Frame frame = three();
    damage.next(frame, page, 1);
    const Box before = seen(frame.items[2].rect);
    frame.items[2].rect.x = 300;
    CHECK(is(damage.next(frame, page, 1), {before, seen(frame.items[2].rect)}));
    CHECK(damage.next(frame, page, 1).empty());
}

CASE("a buffer that was shown two pictures ago gets both changes")
{
    Damage damage;
    Frame frame = three();
    for (int i = 0; i < 4; ++i) {
        damage.next(frame, page, 1);
    }
    frame.items[1].color.red = 0;
    CHECK(is(damage.next(frame, page, 2), {seen(frame.items[1].rect)}));
    frame.items[2].alpha = 0.5f;
    CHECK(is(damage.next(frame, page, 2), {seen(frame.items[1].rect), seen(frame.items[2].rect)}));
    CHECK(is(damage.next(frame, page, 2), {seen(frame.items[2].rect)}));
    CHECK(is(damage.next(frame, page, 4), {seen(frame.items[1].rect), seen(frame.items[2].rect)}));
    CHECK(is(damage.next(frame, page, 5), {all}));
}

CASE("new content counts, whether in another buffer or in the same one")
{
    Damage damage;
    Frame frame = three();
    auto buffer = std::make_shared<Plain>();
    frame.items[1].buffer = buffer;
    damage.next(frame, page, 1);
    CHECK(damage.next(frame, page, 1).empty());
    ++buffer->turn;
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
    frame.items[1].buffer = std::make_shared<Plain>();
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
    frame.items[1].buffer.reset();
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
}

CASE("a buffer that follows another marks the parts that differ, however large it is shown")
{
    Damage damage;
    Frame frame = three();
    const auto first = std::make_shared<Plain>();
    frame.items[1].rect = {40, 40, 100, 50};
    frame.items[1].buffer = first;
    damage.next(frame, page, 1);
    const auto second = std::make_shared<Plain>();
    second->follow(first, Box{4, 2, 6, 3});
    frame.items[1].buffer = second;
    CHECK(is(damage.next(frame, page, 1), {{69, 44, 111, 61}}));
    const auto third = std::make_shared<Plain>();
    third->follow(second, Box{0, 0, 1, 1});
    const auto fourth = std::make_shared<Plain>();
    fourth->follow(third, Box{9, 9, 10, 10});
    CHECK(fourth->steps().size() == 3 && fourth->steps()[2].parts.area() == 4);
    frame.items[1].buffer = fourth;
    frame.items[1].part = {0, 0.5f, 1, 0.5f};
    damage.next(frame, page, 1);
    const auto fifth = std::make_shared<Plain>();
    fifth->follow(fourth, Box{5, 7, 6, 8});
    frame.items[1].buffer = fifth;
    CHECK(is(damage.next(frame, page, 1), {{79, 49, 111, 81}}));
    const auto sixth = std::make_shared<Plain>();
    sixth->follow(fifth, {});
    frame.items[1].buffer = sixth;
    CHECK(damage.next(frame, page, 1).empty());
    ++sixth->turn;
    const auto seventh = std::make_shared<Plain>();
    seventh->follow(sixth, {});
    frame.items[1].buffer = seventh;
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
}

CASE("what comes, goes or changes its height in the pile is drawn again")
{
    Damage damage;
    Frame frame = three();
    damage.next(frame, page, 1);
    const Item gone = frame.items[1];
    frame.items.erase(frame.items.begin() + 1);
    CHECK(is(damage.next(frame, page, 1), {seen(gone.rect)}));
    frame.items.push_back(gone);
    CHECK(is(damage.next(frame, page, 1), {seen(gone.rect)}));
    std::swap(frame.items[1], frame.items[2]);
    const Region turned = damage.next(frame, page, 1);
    CHECK(turned.covers(seen(frame.items[1].rect)) || turned.covers(seen(frame.items[2].rect)));
    CHECK(!turned.contains(5, 5));
}

CASE("a clip or a body that changes marks only what it shapes")
{
    Damage damage;
    Frame frame = three();
    frame.clips = {{{40, 40, 50, 50}, {}, -1}, {{0, 0, 400, 300}, {}, -1}};
    frame.items[1].clip = 0;
    frame.items[2].clip = 1;
    frame.bodies = {{{200, 100, 60, 60}, {}}};
    frame.items[2].body = 0;
    damage.next(frame, page, 1);
    std::swap(frame.clips[0], frame.clips[1]);
    std::swap(frame.items[1].clip, frame.items[2].clip);
    CHECK(damage.next(frame, page, 1).empty());
    frame.clips[1].corners = {5, 5, 5, 5};
    CHECK(is(damage.next(frame, page, 1), {{40, 40, 91, 91}}));
    frame.bodies[0].look.corner = 4;
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[2].rect)}));
    frame.clips[1].outer = 0;
    CHECK(is(damage.next(frame, page, 1), {{40, 40, 91, 91}}));
}

CASE("a layer whose opaque parts change is drawn again with what lies under it")
{
    Damage damage;
    Frame frame = three();
    damage.next(frame, page, 1);
    frame.items[1].opaque = {{0, 0, 5, 5}};
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
    CHECK(damage.next(frame, page, 1).empty());
    frame.items[1].opaque.clear();
    CHECK(is(damage.next(frame, page, 1), {seen(frame.items[1].rect)}));
}

CASE("glass is drawn with everything it looks at, and only when something changes there")
{
    Damage damage;
    Frame frame;
    frame.items = {tile(1, {0, 0, 1200, 900}), tile(2, {140, 100, 20, 20}), tile(3, {900, 700, 20, 20}), tile(4, {200, 100, 100, 100})};
    frame.items[3].blur = 20;
    const Sheet wide{1200, 900, {0, 0, 0, 1}, {1, 1, 1}};
    damage.next(frame, wide, 1);
    frame.items[2].rect.x = 950;
    CHECK(damage.next(frame, wide, 1).area() == 23 * 23 * 2);
    frame.items[1].color.red = 0;
    const Region near = damage.next(frame, wide, 1);
    CHECK(is(near, {{128, 32, 384, 288}}));
}

CASE("light, background and size change the whole screen")
{
    Damage damage;
    Frame frame = three();
    Sheet sheet = page;
    damage.next(frame, sheet, 1);
    sheet.gains[2] = 0.5f;
    CHECK(is(damage.next(frame, sheet, 1), {all}));
    CHECK(damage.next(frame, sheet, 1).empty());
    sheet.background.red = 1;
    CHECK(is(damage.next(frame, sheet, 1), {all}));
    frame.scale = 2;
    CHECK(is(damage.next(frame, sheet, 1), {all}));
    sheet.width = 500;
    CHECK(is(damage.next(frame, sheet, 1), {{0, 0, 500, 300}}));
}

CASE("poses, the lens and colour filters are drawn whole, and once more when they end")
{
    for (const int kind : {0, 1, 2, 3}) {
        Damage damage;
        const Frame plain = three();
        Frame special = three();
        if (kind == 0) {
            special.groups.emplace_back();
        } else if (kind == 1) {
            special.wave.emplace();
        } else if (kind == 2) {
            special.tone.negative = true;
        } else {
            special.lens.zoom = 2;
        }
        damage.next(plain, page, 1);
        CHECK(is(damage.next(special, page, 1), {all}));
        CHECK(is(damage.next(special, page, 1), {all}));
        CHECK(is(damage.next(plain, page, 1), {all}));
        CHECK(damage.next(plain, page, 1).empty());
    }
}

CASE("a picture that never reached the screen is not counted on")
{
    Damage damage;
    Frame frame = three();
    for (int i = 0; i < 3; ++i) {
        damage.next(frame, page, 1);
    }
    frame.items[1].color.red = 0;
    damage.next(frame, page, 1);
    damage.lose();
    CHECK(is(damage.next(frame, page, 1), {all}));
    CHECK(is(damage.next(frame, page, 2), {all}));
    CHECK(damage.next(frame, page, 1).empty());
}

CHECK_MAIN
