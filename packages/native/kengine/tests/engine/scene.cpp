// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "scene.h"

#include <algorithm>
#include <limits>

using namespace kengine;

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

CASE("panes follow their layer")
{
    Scene scene;
    for (LayerId id : {1, 2}) {
        scene.create(id);
    }
    scene.showAtTop(1);
    scene.apply({SetProperty{1, Property::X, 10}, SetParent{2, 1}, SetProperty{2, Property::X, 5}, SetProperty{2, Property::Width, 100},
                 SetProperty{2, Property::Height, 50}, SetProperty{2, Property::Blur, 8}, SetPanes{2, {{1, 2, 30, 7}, {0, 9, 100, 41}}}},
                0);
    const Frame frame = scene.frame({{0, 0, 1000, 800}, 1.25f}, 0);
    CHECK(frame.scale == 1.25f && frame.items.size() == 1 && frame.items[0].blur == 10);
    CHECK((frame.items[0].panes == std::vector<Rect>{{20, 3, 38, 8}, {19, 11, 125, 52}}));
    scene.apply({SetProperty{2, Property::Blur, 0}, SetProperty{2, Property::Dim, 0.5f}}, 0);
    CHECK(scene.frame({{0, 0, 1000, 800}, 1.25f}, 0).items.at(0).panes.empty());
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

CASE("a look shapes everything below its layer and reaches as far as the shadow of the window")
{
    Scene scene;
    box(scene, 1, 100, 100, 200, 100);
    scene.apply({SetColor{1, {}}}, 0);
    box(scene, 2, -30, -40, 260, 180);
    box(scene, 3, 0, 0, 200, 100);
    box(scene, 4, 10, 10, 20, 20);
    const Look resting{10, 1, {1, 1, 1, 0.1f}, 20, {0, 0, 0, 0.2f}};
    const Look lit{12, 1, {1, 1, 1, 0.3f}, 60, {0, 0, 0, 0.4f}};
    scene.apply({SetParent{2, 1}, SetParent{3, 1}, SetParent{4, 3}, SetLooks{1, Looks{resting, lit}}}, 0);
    scene.showAtTop(1);
    Frame frame = scene.frame(screen, 0);
    CHECK(frame.bodies.size() == 1);
    CHECK((frame.bodies[0].rect == Rect{200, 200, 400, 200}));
    NEAR(frame.bodies[0].look.corner, 20, 1e-4);
    NEAR(frame.bodies[0].look.reach, 40, 1e-4);
    CHECK(frame.items.size() == 4);
    CHECK(frame.items[0].paint == Paint::Cut && frame.items[0].rect == frame.bodies[0].rect);
    CHECK(frame.items[1].paint == Paint::Around && frame.items[2].paint == Paint::Lowest && frame.items[3].paint == Paint::Whole);
    CHECK(std::ranges::all_of(frame.items, [](const Item &item) { return item.body == 0; }));

    scene.apply({AnimateCurve{1, Property::Lit, 1, Curve{100 * ms}, 0}}, 0);
    frame = scene.frame(screen, 50 * ms);
    CHECK(frame.moving);
    NEAR(frame.bodies[0].look.corner, 22, 1e-3);
    NEAR(frame.bodies[0].look.lineColor.alpha, 0.2, 1e-4);
    NEAR(frame.bodies[0].look.reach, 80, 1e-3);
    frame = scene.frame(screen, 100 * ms);
    CHECK(!frame.moving);
    NEAR(frame.bodies[0].look.reach, 100, 1e-3);

    scene.apply({SetParent{2, std::nullopt}}, 0);
    frame = scene.frame(screen, 200 * ms);
    CHECK(frame.items.size() == 2 && frame.items[0].paint == Paint::Lowest);
    NEAR(frame.bodies[0].look.reach, 0, 0);

    scene.apply({SetLooks{1, std::nullopt}}, 0);
    frame = scene.frame(screen, 200 * ms);
    CHECK(frame.bodies.empty() && frame.items.size() == 2 && frame.items[0].body == -1);
}

CASE("a still layer is as large as its picture wherever it stands")
{
    for (const int percent : {105, 115, 125, 135, 145, 155, 170}) {
        const float scale = static_cast<float>(percent) / 100;
        for (int at = 1; at < 900; ++at) {
            Scene scene;
            box(scene, 1, float(at), float(at) / 2, 101, 61);
            scene.showAtTop(1);
            const Rect rect = scene.frame({{0, 0, 2000, 800}, scale}, 0).items[0].rect;
            CHECK(rect.x == std::round(rect.x) && rect.y == std::round(rect.y));
            CHECK(rect.width == float((101 * percent + 50) / 100) && rect.height == float((61 * percent + 50) / 100));
            CHECK(std::abs(rect.x * 100 - float(at * percent)) <= 50);
        }
    }
}

CASE("joined layers have no pixel twice and leave none out")
{
    for (float scale = 1; scale < 3; scale += 0.05f) {
        Scene scene;
        box(scene, 1, 454, 214, 920, 580);
        scene.showAtTop(1);
        const std::vector<float> parts{0, 13, 17, 50.5f, 333, 907};
        for (size_t i = 0; i + 1 < parts.size(); ++i) {
            box(scene, 2 + i, parts[i], parts[i] / 2, parts[i + 1] - parts[i], (parts[i + 1] - parts[i]) / 2);
            scene.apply({SetParent{2 + i, 1}, SetHold{2 + i, joined}}, 0);
        }
        const auto items = scene.frame({{0, 0, 2000, 1100}, scale}, 0).items;
        CHECK(items.size() == parts.size());
        for (size_t i = 2; i < items.size(); ++i) {
            CHECK(items[i].rect.x == items[i - 1].rect.right() && items[i].rect.y == items[i - 1].rect.bottom());
        }
        CHECK(items[1].rect.x == items[0].rect.x && items.back().rect.right() == items[0].rect.x + std::round(907 * scale));
    }
}

CASE("an edge exactly between two pixels goes where KWin puts it")
{
    for (const auto &[at, wanted] : std::initializer_list<std::pair<int, int>>{{10, 11}, {30, 31}, {70, 74}, {110, 115}, {130, 137}, {150, 158}, {170, 178}}) {
        Scene scene;
        box(scene, 1, float(at), float(at), float(at), 40);
        scene.apply({SetLooks{1, Looks{}}}, 0);
        scene.showAtTop(1);
        const Frame frame = scene.frame({{0, 0, 2000, 800}, 1.05f}, 0);
        const Rect rect = frame.items.at(0).rect;
        const float up = float((at * 105 + 50) / 100);
        CHECK(rect.x == float(wanted) && rect.y == float(wanted) && rect.width == up);
        CHECK((frame.bodies.at(0).rect == Rect{up, up, rect.width, rect.height}));
    }
}

CASE("the shape of a window is drawn as KWin does it, over its size in whole units")
{
    const auto shape = [](const Rect &place, Size whole) {
        Scene scene;
        box(scene, 1, place.x, place.y, place.width, place.height);
        scene.apply({SetLooks{1, Looks{}, whole}}, 0);
        scene.showAtTop(1);
        const Frame frame = scene.frame({{0, 0, 2000, 1100}, 1.05f}, 0);
        CHECK(frame.items.at(0).rect == Rect(std::round(place.x * 1.05f), std::round(place.y * 1.05f), std::round(place.width * 1.05f), std::round(place.height * 1.05f)));
        return frame.bodies.at(0).rect;
    };
    const Rect across = shape({0, 540 / 1.05f, 1920 / 1.05f, 482 / 1.05f}, {1829, 459});
    NEAR(across.width, 1920 * 1920 / 1920.45, 0.01);
    NEAR(across.height, 482, 0.001);
    const Rect along = shape({0, 36, 960 / 1.05f, 983.4f / 1.05f}, {914, 937});
    NEAR(along.width, 960, 0.001);
    NEAR(along.height, 983.4 * 984 / 983.85, 0.01);
    const Rect told = shape({0, 36, 960 / 1.05f, 983.4f / 1.05f}, {});
    NEAR(told.height, 983, 0.001);
    NEAR(shape({354, 110, 1120, 788}, {1120, 788}).height, 827.4 * 827 / 827.4, 0.01);
    NEAR(shape({378, 126, 1120, 788}, {1120, 788}).height, 827.4 * 828 / 827.4, 0.01);
}

CASE("the shape of a window with a shadow of its own is stretched together with that shadow")
{
    const auto shape = [](const Rect &place, const Rect &surface, float scale) {
        Scene scene;
        box(scene, 1, place.x, place.y, place.width, place.height);
        box(scene, 2, surface.x, surface.y, surface.width, surface.height);
        scene.apply({SetParent{2, 1}, SetLooks{1, Looks{}, {place.width, place.height}}}, 0);
        scene.showAtTop(1);
        return scene.frame({{0, 0, 2000, 1100}, scale}, 0).bodies.at(0).rect;
    };
    const Rect place{85, 57, 1741 / 1.05f, 939 / 1.05f};
    const Rect plain = shape(place, {0, 0, 1658, 894}, 1.05f);
    CHECK(plain.x == 89 && plain.y == 60);
    NEAR(plain.width, 1741, 0.001);

    const Rect shaded = shape(place, {-23, -23, 1704, 940}, 1.05f);
    const double across = 1789 / (1704 * 1.05);
    NEAR(shaded.x, 65 + 24 * across, 0.001);
    NEAR(shaded.right(), 65 + (24 + 1741) * across, 0.001);
    NEAR(shaded.y, 60, 0.001);
    NEAR(shaded.height, 939, 0.001);

    CHECK((shape({1296, 150, 446, 800}, {-23, -20, 492, 849}, 1) == Rect{1296, 150, 446, 800}));
    CHECK(shape(place, {-0.0001f, 0, 1658, 894}, 1.05f) == plain);
}

CASE("a moved window keeps its picture in step with its frame until it is drawn again")
{
    Scene scene;
    box(scene, 1, 20, 20, 200, 100);
    box(scene, 2, 0, 0, 200, 100);
    scene.apply({SetParent{2, 1}, SetLooks{1, Looks{}}, SetBuffer{2, std::make_shared<Picture>(), 1}}, 0);
    scene.showAtTop(1);
    const auto apart = [&scene](float scale) {
        const Frame frame = scene.frame({{0, 0, 2000, 800}, scale}, 0);
        const Rect rect = frame.items.at(1).rect;
        const Rect body = frame.bodies.at(0).rect;
        CHECK(frame.items[1].layer == 2 && rect.x == std::round(rect.x) && rect.y == std::round(rect.y));
        return std::pair(body.x - rect.x, body.y - rect.y);
    };
    const auto move = [&scene](float x, float y) {
        scene.apply({SetProperty{1, Property::X, x}, SetProperty{1, Property::Y, y}}, 0);
    };
    const auto draw = [&scene] {
        scene.apply({SetBuffer{2, std::make_shared<Picture>(), 1}}, 0);
    };
    const std::pair together{0.0f, 0.0f};
    CHECK(apart(1.05f) == together);
    move(30, 110);
    CHECK(apart(1.05f) == together);
    draw();
    CHECK((apart(1.05f) == std::pair{1.0f, 1.0f}));
    move(40, 170);
    CHECK((apart(1.05f) == std::pair{1.0f, 1.0f}));
    draw();
    CHECK((apart(1.05f) == std::pair{0.0f, 1.0f}));
    CHECK(apart(1.25f) == together);
}

CASE("a moved window is drawn again when it takes another number of pixels")
{
    Scene scene;
    box(scene, 1, 20, 110, 200, 93);
    box(scene, 2, 0, 0, 200, 93);
    scene.apply({SetParent{2, 1}, SetLooks{1, Looks{}}, SetBuffer{2, std::make_shared<Picture>(), 1}}, 0);
    scene.showAtTop(1);
    const auto apart = [&scene](float y) {
        scene.apply({SetProperty{1, Property::Y, y}}, 0);
        const Frame frame = scene.frame({{0, 0, 2000, 800}, 1.05f}, 0);
        return frame.bodies.at(0).rect.y - frame.items.at(1).rect.y;
    };
    CHECK(apart(110) == 1);
    CHECK(apart(110.2f) == 1);
    CHECK(apart(110.4f) == 0);
    CHECK(apart(110.2f) == 0);
    CHECK(apart(110) == 0);
}

CASE("a window without a shadow ends where its rectangle ends on the screen, like under KWin")
{
    const View view{{0, 0, 2000, 1100}, 1.05f};
    const auto kept = [&](const Rect &place, const Rect &shadow, bool trimmed) -> std::optional<Rect> {
        Scene scene;
        scene.create(1);
        box(scene, 2, 0, 0, place.width, place.height);
        box(scene, 3, shadow.x, shadow.y, shadow.width, shadow.height);
        scene.apply({SetProperty{1, Property::X, place.x}, SetProperty{1, Property::Y, place.y}, SetParent{2, 1}, SetParent{3, 1}, SetOrder{3, -1}}, 0);
        scene.setTrimmed(1, trimmed);
        scene.showAtTop(1);
        CHECK(scene.picture({1}, view, 0).clips.empty());
        const Frame frame = scene.frame(view, 0);
        CHECK(frame.items.size() == 2 && frame.clips.size() <= 1);
        for (const Item &item : frame.items) {
            CHECK(item.clip == (frame.clips.empty() ? -1 : 0));
        }
        return frame.clips.empty() ? std::nullopt : std::optional(frame.clips[0].rect);
    };
    const Rect inside{10, 10, 20, 20};
    CHECK((kept({354, 158, 295, 218}, inside, true) == Rect{372, 166, 309, 229}));
    CHECK((kept({648, 230, 339, 482}, inside, true) == Rect{680, 242, 356, 506}));
    CHECK(!kept({648, 230, 339, 482}, inside, false));
    CHECK(!kept({378, 178, 295, 218}, inside, true));
    CHECK((kept({354, 158, 295, 218}, {-8, -8, 311, 234}, true) == Rect{363, 158, 327, 245}));
    CHECK(!kept({354.2f, 158, 295, 218}, inside, true));

    Scene scene;
    box(scene, 1, 354, 158, 295, 218);
    box(scene, 2, 100, 100, 500, 500);
    box(scene, 3, 0, 0, 500, 500);
    scene.apply({SetParent{2, 1}, SetParent{3, 2}, SetClip{1, true}, SetClip{2, true}}, 0);
    scene.setTrimmed(1, true);
    scene.showAtTop(1);
    const Frame frame = scene.frame(view, 0);
    CHECK(frame.clips.size() == 3 && frame.clips[0].outer == 2 && frame.clips[1].outer == 0 && frame.clips[2].outer == -1);
    CHECK(frame.items[0].clip == 2 && frame.items[1].clip == 0 && frame.items[2].clip == 1);
    CHECK((frame.clips[2].rect == Rect{372, 166, 309, 229}));
}

CASE("a grounded layer and its panes are rounded where they are on the screen")
{
    const auto shown = [](float x, uint32_t hold, float ground = 0) {
        Scene scene;
        box(scene, 1, x, 57, 200, 100);
        for (const LayerId id : {2, 3}) {
            scene.create(id);
            scene.apply({SetParent{id, id - 1}, SetHold{id, hold}, SetProperty{id, Property::X, 3}, SetProperty{id, Property::Y, 4}, SetProperty{id, Property::Width, 20},
                         SetProperty{id, Property::Height, 23}},
                        0);
        }
        scene.apply({SetClip{2, true}, SetProperty{3, Property::Blur, 8}, SetPanes{3, {{0, 1, 4, 9}}}}, 0);
        scene.setTrimmed(1, true);
        scene.showAtTop(1);
        const Frame frame = scene.frame({{ground, 0, 1000, 800}, 1.05f}, 0);
        return std::array{frame.clips.at(0).rect, frame.items.at(1).rect, frame.items.at(1).panes.at(0)};
    };
    CHECK((shown(57, grounded) == std::array{Rect{63, 64, 21, 24}, Rect{66, 68, 21, 24}, Rect{66, 69, 4, 10}}));
    CHECK((shown(57.4f, grounded) == shown(57, grounded)));
    CHECK(shown(66, grounded)[1].x == 76 && shown(66, 0)[1].x == 75);
    CHECK(shown(1057, grounded, 1000)[2].x == std::round(1063 * 1.05) - 1050);
}

CASE("a layer can be shown in several places, each cut to its own room")
{
    Scene scene;
    CHECK(scene.create(1) && scene.create(2));
    scene.apply({SetParent{2, 1}, SetHold{2, grounded}, SetColor{2, {1, 0, 0, 1}}, SetProperty{2, Property::Width, 101}, SetProperty{2, Property::Height, 40},
                 SetProperty{1, Property::X, 10}, SetProperty{1, Property::Width, 101}, SetProperty{1, Property::Height, 40}}, 0);
    scene.showAtTop(1);
    const auto rects = [&](float scale) {
        std::vector<std::pair<Rect, Rect>> all;
        const Frame frame = scene.frame({{0, 0, 400, 100}, scale}, 0);
        for (const Item &item : frame.items) {
            all.emplace_back(item.rect, item.clip < 0 ? Rect{} : frame.clips[item.clip].rect);
        }
        return all;
    };
    const auto resting = rects(1.05f);
    CHECK(resting.size() == 1 && resting.front().second.empty());
    scene.setShowings(1, std::vector<Showing>{{{-50, 0}, {0, 0, 40, 100}}, {{300, 5}, {200, 0, 200, 100}}, {{900, 0}, {900, 0, 400, 100}}});
    const auto twice = rects(1);
    CHECK(twice.size() == 2);
    CHECK((twice.front() == std::pair{Rect{-40, 0, 101, 40}, Rect{0, 0, 40, 100}}));
    CHECK((twice.back() == std::pair{Rect{310, 5, 101, 40}, Rect{200, 0, 200, 100}}));
    const auto scaled = rects(1.05f);
    CHECK(scaled.size() == 2 && (scaled.back() == std::pair{Rect{326, 5, 106, 42}, Rect{210, 0, 210, 105}}));
    CHECK((scene.bounds(1, 0) == Rect{10, 0, 101, 40}) && scene.picture({1}, {{0, 0, 400, 100}, 1}, 0).items.size() == 1);
    scene.setShowings(1, std::vector<Showing>{});
    CHECK(rects(1).empty());
    scene.setShowings(1, std::nullopt);
    CHECK(rects(1.05f) == resting);
}

CASE("programs cannot touch the light of a window")
{
    CHECK(propertyFrom(clientPropertyCount) == Property::Zoom);
    CHECK(!propertyFrom(clientPropertyCount + 1));
}

CHECK_MAIN
