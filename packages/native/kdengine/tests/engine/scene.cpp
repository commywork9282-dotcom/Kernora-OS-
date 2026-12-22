// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "scene.h"

#include <limits>

using namespace kdengine;

static constexpr Nanoseconds ms = 1000000;
static constexpr Color white{1, 1, 1, 1};
static constexpr View screen{{0, 0, 1000, 800}, 2};

struct Picture : Buffer {
    uint32_t width() const override
    {
        return 200;
    }
    uint32_t height() const override
    {
        return 100;
    }
};

static void box(Scene &scene, LayerId id, float x, float y, float width, float height)
{
    scene.create(id);
    scene.apply({SetColor{id, white}, SetProperty{id, Property::X, x}, SetProperty{id, Property::Y, y}, SetProperty{id, Property::Width, width},
                 SetProperty{id, Property::Height, height}},
                0);
}

CASE("only layers under the top are drawn")
{
    Scene scene;
    box(scene, 1, 10, 20, 30, 40);
    CHECK(scene.frame(screen, 0).items.empty());
    scene.showAtTop(1);
    const Frame frame = scene.frame(screen, 0);
    CHECK(frame.items.size() == 1);
    CHECK((frame.items[0].rect == Rect{20, 40, 60, 80}));
    CHECK(!frame.moving);
}

CASE("children follow their parent and draw above it")
{
    Scene scene;
    box(scene, 1, 100, 100, 200, 100);
    box(scene, 2, 10, 5, 20, 20);
    scene.apply({SetParent{2, 1}, SetProperty{1, Property::Scale, 0.5}, SetProperty{1, Property::Alpha, 0.5}, SetProperty{2, Property::Alpha, 0.5}}, 0);
    scene.showAtTop(1);
    const Frame frame = scene.frame({{0, 0, 1000, 800}, 1}, 0);
    CHECK(frame.items.size() == 2);
    CHECK((frame.items[0].rect == Rect{150, 125, 100, 50}));
    CHECK((frame.items[1].rect == Rect{155, 127.5, 10, 10}));
    NEAR(frame.items[1].alpha, 0.25, 1e-6);
}

CASE("order decides, equal orders keep their turn")
{
    Scene scene;
    for (LayerId id = 1; id <= 4; ++id) {
        box(scene, id, 0, 0, 10, 10);
        scene.showAtTop(id);
    }
    scene.apply({SetOrder{1, 5}, SetOrder{3, -1}}, 0);
    const Frame frame = scene.frame(screen, 0);
    CHECK(frame.items.size() == 4);
    CHECK(frame.items[0].layer == 3 && frame.items[1].layer == 2 && frame.items[2].layer == 4 && frame.items[3].layer == 1);
}

CASE("a layer cannot become its own grandparent")
{
    Scene scene;
    box(scene, 1, 0, 0, 10, 10);
    box(scene, 2, 0, 0, 10, 10);
    box(scene, 3, 0, 0, 10, 10);
    scene.apply({SetParent{2, 1}, SetParent{3, 2}}, 0);
    scene.showAtTop(1);
    scene.apply({SetParent{1, 3}, SetParent{1, 1}}, 0);
    CHECK(scene.frame(screen, 0).items.size() == 3);
}

CASE("destroying a parent hides its children, they can be used again")
{
    Scene scene;
    box(scene, 1, 0, 0, 10, 10);
    box(scene, 2, 0, 0, 10, 10);
    scene.apply({SetParent{2, 1}}, 0);
    scene.showAtTop(1);
    scene.destroy(1);
    CHECK(!scene.exists(1) && scene.exists(2));
    CHECK(scene.frame(screen, 0).items.empty());
    scene.showAtTop(2);
    CHECK(scene.frame(screen, 0).items.size() == 1);
    scene.apply({SetColor{1, white}, SetParent{2, 1}, SetProperty{99, Property::X, 1}}, 0);
    CHECK(scene.frame(screen, 0).items.size() == 1);
}

CASE("clips are chained and rounded")
{
    Scene scene;
    box(scene, 1, 0, 0, 100, 100);
    box(scene, 2, 10, 10, 50, 50);
    box(scene, 3, 0, 0, 500, 500);
    scene.apply({SetParent{2, 1}, SetParent{3, 2}, SetClip{1, true}, SetClip{2, true}, SetCorners{2, {8, 8, 0, 0}}}, 0);
    scene.showAtTop(1);
    const Frame frame = scene.frame(screen, 0);
    CHECK(frame.clips.size() == 2);
    CHECK(frame.items[0].clip == -1);
    CHECK(frame.items[1].clip == 0);
    CHECK(frame.items[2].clip == 1);
    CHECK(frame.clips[1].outer == 0);
    CHECK((frame.clips[1].corners == Corners{16, 16, 0, 0}));
}

CASE("corners never exceed half of the shorter side")
{
    Scene scene;
    box(scene, 1, 0, 0, 100, 20);
    scene.apply({SetProperty{1, Property::Corner, 400}}, 0);
    scene.showAtTop(1);
    CHECK((scene.frame(screen, 0).items[0].corners == Corners{20, 20, 20, 20}));
}

CASE("a buffer gives the size when none is set")
{
    Scene scene;
    scene.create(1);
    scene.apply({SetBuffer{1, std::make_shared<Picture>(), 2}}, 0);
    scene.showAtTop(1);
    CHECK((scene.frame(screen, 0).items[0].rect == Rect{0, 0, 200, 100}));
    scene.apply({SetBuffer{1, nullptr, 1}}, 0);
    CHECK(scene.frame(screen, 0).items.empty());
}

CASE("resting layers sit on whole pixels, moving ones do not")
{
    Scene scene;
    box(scene, 1, 10.3f, 0, 20, 20);
    scene.showAtTop(1);
    CHECK(scene.frame({{0, 0, 1000, 800}, 1}, 0).items[0].rect.x == 10);
    scene.apply({AnimateSpring{1, Property::X, 200, {380, 1}, std::nullopt, 0}}, 0);
    const float moving = scene.frame({{0, 0, 1000, 800}, 1}, 40 * ms).items[0].rect.x;
    CHECK(moving > 10.3f && moving != std::round(moving));
    CHECK(scene.frame({{0, 0, 1000, 800}, 1}, 5000 * ms).items[0].rect.x == 200);
}

CASE("an animation reports its end once")
{
    Scene scene;
    box(scene, 1, 0, 0, 10, 10);
    scene.showAtTop(1);
    scene.apply({AnimateSpring{1, Property::X, 100, {380, 1}, std::nullopt, 0}, AnimateCurve{1, Property::Alpha, 0, {100 * ms, 0.4, 0, 1, 1}, 0}}, 0);
    CHECK(scene.frame(screen, 50 * ms).moving);
    int alpha = 0;
    int x = 0;
    for (Nanoseconds now = 60 * ms; now < 3000 * ms; now += 8 * ms) {
        for (const Finished &finished : scene.frame(screen, now).finished) {
            alpha += finished.property == Property::Alpha && finished.value == 0;
            x += finished.property == Property::X && finished.value == 100;
        }
    }
    CHECK(alpha == 1 && x == 1);
    CHECK(!scene.frame(screen, 3000 * ms).moving);
}

CASE("an overshooting spring never gives a negative size or opacity above one")
{
    Scene scene;
    box(scene, 1, 0, 0, 10, 10);
    scene.showAtTop(1);
    scene.apply({SetProperty{1, Property::Alpha, 0.5}, AnimateSpring{1, Property::Alpha, 1, {900, 0.1}, std::nullopt, 0},
                 AnimateSpring{1, Property::Width, 1, {900, 0.1}, std::nullopt, 0}},
                0);
    for (Nanoseconds now = 0; now < 1000 * ms; now += 4 * ms) {
        for (const Item &item : scene.frame(screen, now).items) {
            CHECK(item.alpha <= 1 && item.rect.width >= 0);
        }
    }
}

CASE("bounds match what is drawn")
{
    Scene scene;
    box(scene, 1, 100, 50, 200, 100);
    box(scene, 2, 10, 10, 40, 40);
    scene.apply({SetParent{2, 1}, SetProperty{1, Property::Scale, 0.5}}, 0);
    CHECK(!scene.bounds(2, 0));
    scene.showAtTop(1);
    const Rect bounds = *scene.bounds(2, 0);
    const Rect drawn = scene.frame({{0, 0, 1000, 800}, 1}, 0).items[1].rect;
    NEAR(bounds.x, drawn.x, 1e-4);
    NEAR(bounds.y, drawn.y, 1e-4);
    NEAR(bounds.width, drawn.width, 1e-4);
}

CASE("bad values are refused")
{
    CHECK(!propertyFrom(0) && !propertyFrom(11) && propertyFrom(10) == Property::Zoom);
    CHECK(!acceptable(Property::Alpha, 1.5f) && !acceptable(Property::Scale, -1) && !acceptable(Property::Blur, 5000));
    CHECK(!acceptable(Property::X, std::numeric_limits<float>::infinity()) && !acceptable(Property::X, std::nanf("")));
    CHECK(acceptable(Property::X, -5000) && acceptable(Property::Alpha, 0));
}

CASE("held layers follow the edges of their parent")
{
    Scene scene;
    box(scene, 1, 100, 100, 200, 100);
    box(scene, 2, 10, 5, 20, 20);
    box(scene, 3, 30, 5, 40, 20);
    box(scene, 4, 7, 9, 13, 11);
    scene.apply({SetParent{2, 1}, SetHold{2, RightEdge | BottomEdge}, SetParent{3, 1}, SetHold{3, LeftEdge | RightEdge}, SetParent{4, 1},
                 SetHold{4, allEdges}, SetInput{1, Rect{}}},
                0);
    scene.showAtTop(1);
    const View plain{{0, 0, 1000, 800}, 1};
    const Frame frame = scene.frame(plain, 0);
    CHECK((frame.items[1].rect == Rect{270, 175, 20, 20}));
    CHECK((frame.items[2].rect == Rect{130, 105, 130, 20}));
    CHECK((frame.items[3].rect == Rect{107, 109, 180, 80}));
    CHECK((scene.bounds(2, 0) == Rect{270, 175, 20, 20}));
    CHECK(scene.size(3, 0)->width == 130);
    CHECK((scene.inside(4, {110, 110}, 0)->x == 3));

    scene.apply({SetProperty{1, Property::Width, 300}, SetProperty{1, Property::Height, 60}}, 0);
    CHECK((scene.bounds(2, 0) == Rect{370, 135, 20, 20}));
    CHECK((scene.bounds(3, 0) == Rect{130, 105, 230, 20}));
    CHECK((scene.bounds(4, 0) == Rect{107, 109, 280, 40}));
    CHECK(scene.hit(1, {375, 151}, 0) == 2);
    CHECK(scene.hit(1, {355, 106}, 0) == 3);
    CHECK(scene.hit(1, {375, 106}, 0) == 0);

    scene.apply({SetProperty{1, Property::Width, 10}}, 0);
    CHECK(scene.size(3, 0)->width == 0);
}

CASE("a held layer meets the edge of its parent at every scale")
{
    for (const float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.25f}) {
        for (float width = 100; width < 112; ++width) {
            Scene scene;
            box(scene, 1, 33, 17, width, 48);
            box(scene, 2, 0, 0, 31, 48);
            box(scene, 3, 31, 0, 40, 48);
            box(scene, 4, 0, 0, 40, 48);
            scene.apply({SetParent{2, 1}, SetParent{3, 1}, SetHold{3, LeftEdge | RightEdge}, SetParent{4, 1}, SetHold{4, RightEdge}}, 0);
            scene.showAtTop(1);
            const Frame frame = scene.frame({{0, 0, 1000, 800}, scale}, 0);
            CHECK(frame.items[3].rect.right() == frame.items[0].rect.right());
            CHECK(frame.items[2].rect.x == frame.items[1].rect.right());
            CHECK(frame.items[2].rect.right() == frame.items[3].rect.x);
        }
    }
}

CASE("four thousand nested layers are fine")
{
    Scene scene;
    for (LayerId id = 1; id <= 4096; ++id) {
        box(scene, id, 0, 0, 10, 10);
        if (id > 1) {
            scene.apply({SetParent{id, id - 1}}, 0);
        }
    }
    scene.showAtTop(1);
    CHECK(scene.frame(screen, 0).items.size() == 4096);
}

CHECK_MAIN
