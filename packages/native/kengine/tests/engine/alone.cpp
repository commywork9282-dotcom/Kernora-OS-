// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "render/alone.h"

#include <drm_fourcc.h>
#include <functional>
#include <span>
#include <vector>

using namespace kengine;

namespace
{
struct Film final : Buffer {
    explicit Film(uint32_t wide = 400, uint32_t format = DRM_FORMAT_XRGB8888, bool known = true)
        : picture{wide, 300, format, 0, 1}
        , imported(known)
    {
    }
    uint32_t width() const override { return picture.width; }
    uint32_t height() const override { return picture.height; }
    const DmaBuffer *dma() const override { return &picture; }
    const DmaTexture *dmaTexture() const override { return imported ? &texture : nullptr; }

    DmaBuffer picture;
    DmaTexture texture;
    bool imported;
};

struct Dot final : Buffer {
    explicit Dot(uint32_t pixel, uint32_t wide = 1, bool opaque = false)
        : colours(wide, pixel)
        , shown{std::as_bytes(std::span(colours)), wide * 4, opaque}
    {
    }
    uint32_t width() const override { return static_cast<uint32_t>(colours.size()); }
    uint32_t height() const override { return 1; }
    const Pixels *pixels() const override { return &shown; }

    std::vector<uint32_t> colours;
    Pixels shown;
};

Item filling(const std::shared_ptr<Buffer> &buffer)
{
    Item item;
    item.layer = 2;
    item.rect = {0, 0, 400, 300};
    item.buffer = buffer;
    return item;
}

Item panel(Rect rect = {0, 0, 400, 20})
{
    Item item;
    item.layer = 3;
    item.rect = rect;
    item.color = {0, 0, 0, 1};
    return item;
}

const std::shared_ptr<Buffer> film = std::make_shared<Film>();

bool alone(const Frame &frame)
{
    return aloneOn(frame, 400, 300) != nullptr;
}

bool aloneWith(const std::function<void(Frame &, Item &)> &change)
{
    Frame frame;
    frame.items = {panel(), filling(film)};
    change(frame, frame.items.back());
    return alone(frame);
}
}

CASE("a picture that fills the screen is alone on it, whatever lies below")
{
    Frame frame;
    CHECK(!alone(frame));
    frame.items = {panel(), filling(film)};
    CHECK(aloneOn(frame, 400, 300) == film);
    frame.items.push_back(panel({0, 0, 400, 20}));
    CHECK(!alone(frame));
    frame.items.back().alpha = 0;
    CHECK(alone(frame));
    frame.items.back() = panel({0, 300, 400, 20});
    CHECK(alone(frame));
    frame.items.back() = panel({399, 0, 20, 20});
    CHECK(!alone(frame));
    frame.items.back() = panel();
    frame.items.back().color = {};
    CHECK(alone(frame));
    frame.items.back().blur = 10;
    CHECK(!alone(frame));
    frame.items = {filling(film), panel({0, 0, 400, 300})};
    CHECK(!alone(frame));
}

CASE("a tiny picture with nothing in it does not count")
{
    const auto under = [](const std::shared_ptr<Buffer> &buffer) {
        Frame frame;
        frame.items = {filling(film), filling(buffer)};
        frame.items.back().rect = {0, 0, static_cast<float>(buffer->width()), 1};
        return alone(frame);
    };
    CHECK(under(std::make_shared<Dot>(0)));
    CHECK(!under(std::make_shared<Dot>(0x01000000)));
    CHECK(!under(std::make_shared<Dot>(0, 1, true)));
    CHECK(!under(std::make_shared<Dot>(0, 65)));
}

CASE("a picture that must be drawn differently is not shown as it is")
{
    CHECK(aloneWith([](Frame &, Item &) {}));
    CHECK(!aloneWith([](Frame &, Item &item) { item.alpha = 0.99f; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.dim = 0.1f; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.light = 0.9f; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.negative = true; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.corners = {8, 8, 8, 8}; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.rect.x = 0.5f; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.rect.width = 399; }));
    CHECK(!aloneWith([](Frame &, Item &item) { item.part = {0, 0, 0.5f, 1}; }));
    CHECK(!aloneWith([](Frame &frame, Item &item) {
        frame.groups.emplace_back();
        item.group = 0;
    }));
    CHECK(!aloneWith([](Frame &frame, Item &item) {
        frame.clips.push_back({{0, 0, 400, 299}, {}});
        item.clip = 0;
    }));
    CHECK(aloneWith([](Frame &frame, Item &item) {
        frame.clips.push_back({{0, 0, 400, 300}, {}});
        item.clip = 0;
    }));
    CHECK(!aloneWith([](Frame &frame, Item &item) {
        frame.bodies.push_back({{0, 0, 400, 300}, {.line = 1}});
        item.body = 0;
    }));
    CHECK(aloneWith([](Frame &frame, Item &item) {
        frame.bodies.push_back({{0, 0, 400, 300}, {}});
        item.body = 0;
    }));
    CHECK(!aloneWith([](Frame &frame, Item &) { frame.tone.negative = true; }));
    CHECK(!aloneWith([](Frame &frame, Item &) { frame.lens.zoom = 1.5f; }));
    CHECK(!aloneWith([](Frame &frame, Item &) { frame.wave.emplace(); }));
}

CASE("only a picture of the GPU in the size of the screen, and with nothing to see through")
{
    const auto shown = [](const std::shared_ptr<Buffer> &buffer, std::vector<Box> opaque = {}) {
        Frame frame;
        frame.items = {filling(buffer)};
        frame.items.back().opaque = std::move(opaque);
        return alone(frame);
    };
    CHECK(shown(film));
    CHECK(!shown(std::make_shared<Film>(800)));
    CHECK(!shown(std::make_shared<Film>(400, DRM_FORMAT_XRGB8888, false)));
    CHECK(!shown(std::make_shared<Film>(400, DRM_FORMAT_ARGB8888)));
    CHECK(!shown(std::make_shared<Film>(400, DRM_FORMAT_ARGB8888), {{0, 0, 400, 200}}));
    CHECK(shown(std::make_shared<Film>(400, DRM_FORMAT_ARGB8888), {{0, 0, 400, 300}}));
    Frame frame;
    frame.items = {panel({0, 0, 400, 300})};
    CHECK(!alone(frame));
}

CHECK_MAIN
