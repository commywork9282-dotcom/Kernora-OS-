// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "damage.h"
#include "effects/ripple.h"
#include "loop.h"
#include "render/dmabuf.h"
#include "render/gpu.h"
#include "render/kawase.h"
#include "render/renderer.h"
#include "render/shares.h"
#include "vision.h"

#include <algorithm>
#include <array>
#include <drm_fourcc.h>
#include <random>
#include <string>
#include <vector>

using namespace kengine;

struct Shot {
    int width;
    int height;
    std::vector<uint8_t> data;

    std::array<int, 4> at(int x, int y) const
    {
        const uint8_t *p = &data[size_t(y * width + x) * 4];
        return {p[0], p[1], p[2], p[3]};
    }
};

struct Picture : Buffer {
    Picture(uint32_t across, uint32_t along, uint32_t spare = 0)
        : m_width(across)
        , m_height(along)
        , m_stride((across + spare) * 4)
        , m_data(size_t(m_stride) * along)
    {
        m_pixels = {m_data, m_stride, false};
    }
    void set(uint32_t x, uint32_t y, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
    {
        const size_t at = size_t(y) * m_stride + x * 4;
        m_data[at] = std::byte{blue};
        m_data[at + 1] = std::byte{green};
        m_data[at + 2] = std::byte{red};
        m_data[at + 3] = std::byte{alpha};
        ++m_revision;
    }
    void copy(const Picture &from, uint32_t x, uint32_t y)
    {
        std::copy_n(&from.m_data[size_t(y) * from.m_stride + x * 4], 4, &m_data[size_t(y) * m_stride + x * 4]);
    }
    void ignoreAlpha()
    {
        m_pixels.opaque = true;
    }
    uint32_t width() const override
    {
        return m_width;
    }
    uint32_t height() const override
    {
        return m_height;
    }
    uint64_t revision() const override
    {
        return m_revision;
    }
    const Pixels *pixels() const override
    {
        return &m_pixels;
    }

private:
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_stride;
    std::vector<std::byte> m_data;
    Pixels m_pixels;
    uint64_t m_revision = 0;
};

static Gpu &gpu()
{
    static const std::unique_ptr<Gpu> shared = Gpu::headless();
    if (!shared) {
        std::cerr << "no headless EGL\n";
        std::exit(1);
    }
    return *shared;
}

static Shot shoot(Renderer &renderer, const Frame &frame, int width, int height, Color background = {0, 0, 0, 1})
{
    const Texture target(width, height, GL_RGBA8);
    renderer.draw(frame, target.framebuffer(), width, height, background);
    Shot shot{width, height, std::vector<uint8_t>(size_t(width) * height * 4)};
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer());
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, shot.data.data());
    if (glGetError() != GL_NO_ERROR) {
        check::fail(__FILE__, __LINE__, "GL error");
    }
    return shot;
}

static Item box(Rect rect, Color color, Corners corners = {})
{
    Item item;
    item.rect = rect;
    item.color = color;
    item.corners = corners;
    return item;
}

static Frame of(std::vector<Item> items, std::vector<Clip> clips = {})
{
    Frame frame;
    frame.items = std::move(items);
    frame.clips = std::move(clips);
    return frame;
}

CASE("shaders build")
{
    CHECK(Renderer(gpu()).valid());
}

CASE("row zero is the top and edges on whole pixels are sharp")
{
    Renderer renderer(gpu());
    const Shot shot = shoot(renderer, of({box({2, 1, 3, 2}, {1, 0, 0, 1})}), 10, 10);
    for (int y = 0; y < 10; ++y) {
        for (int x = 0; x < 10; ++x) {
            const bool inside = x >= 2 && x < 5 && y >= 1 && y < 3;
            CHECK(shot.at(x, y)[0] == (inside ? 255 : 0));
        }
    }
}

CASE("a turned picture has every pixel at its place, and only the parts that are asked for")
{
    Renderer renderer(gpu());
    const Extent size{5, 3};
    const Texture easel(size.width, size.height, GL_RGBA8);
    std::vector<Item> items;
    const auto shade = [](int x, int y) {
        return Color{static_cast<float>(x * 50) / 255, static_cast<float>(y * 100) / 255, 0.2f, 1};
    };
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            items.push_back(box({static_cast<float>(x), static_cast<float>(y), 1, 1}, shade(x, y)));
        }
    }
    renderer.draw(of(items), easel.framebuffer(), size.width, size.height, {0, 0, 0, 1});
    for (uint32_t kind = 0; kind < turns; ++kind) {
        const Turn turn{kind};
        const Extent panel = turned(size, turn);
        const Texture target(panel.width, panel.height, GL_RGBA8);
        const auto read = [&] {
            Shot shot{panel.width, panel.height, std::vector<uint8_t>(size_t(panel.width * panel.height) * 4)};
            glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer());
            glReadPixels(0, 0, panel.width, panel.height, GL_RGBA, GL_UNSIGNED_BYTE, shot.data.data());
            return shot;
        };
        const Box only{1, 0, 2, 2};
        for (const bool whole : {false, true}) {
            glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer());
            glClearColor(1, 1, 1, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            const Region part = turned(only, size, turn);
            renderer.turn(easel, target.framebuffer(), turn, whole ? nullptr : &part);
            const Shot shot = read();
            for (int y = 0; y < size.height; ++y) {
                for (int x = 0; x < size.width; ++x) {
                    const Box there = turned(Box{x, y, x + 1, y + 1}, size, turn);
                    const bool drawn = whole || (x == 1 && y < 2);
                    CHECK((shot.at(there.left, there.top) == (drawn ? std::array{x * 50, y * 100, 51, 255} : std::array{255, 255, 255, 255})));
                }
            }
        }
    }
}

CASE("opacity is blended once")
{
    Renderer renderer(gpu());
    Item item = box({0, 0, 4, 4}, {1, 1, 1, 0.5});
    item.alpha = 0.5;
    NEAR(shoot(renderer, of({item}), 4, 4).at(1, 1)[0], 63.75, 1);
}

CASE("a rounded corner covers the right area")
{
    Renderer renderer(gpu());
    const Shot shot = shoot(renderer, of({box({0, 0, 100, 100}, {1, 1, 1, 1}, {40, 0, 20, 0})}), 100, 100);
    double missing[4] = {};
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 100; ++x) {
            const int corner = y < 50 ? (x < 50 ? 0 : 1) : (x < 50 ? 3 : 2);
            missing[corner] += 1 - shot.at(x, y)[0] / 255.0;
        }
    }
    const double square = 1 - M_PI / 4;
    NEAR(missing[0], 1600 * square, 3);
    NEAR(missing[1], 0, 0.01);
    NEAR(missing[2], 400 * square, 2);
    NEAR(missing[3], 0, 0.01);
}

CASE("an edge between pixels is soft")
{
    Renderer renderer(gpu());
    const Shot shot = shoot(renderer, of({box({1.5, 0, 4, 4}, {1, 1, 1, 1})}), 8, 4);
    NEAR(shot.at(1, 1)[0], 127.5, 2);
    CHECK(shot.at(2, 1)[0] == 255);
    NEAR(shot.at(5, 1)[0], 127.5, 2);
    CHECK(shot.at(6, 1)[0] == 0);
}

CASE("pictures are sharp, have the right colours and honour the stride")
{
    Renderer renderer(gpu());
    const auto picture = std::make_shared<Picture>(3, 2, 5);
    picture->set(0, 0, 255, 0, 0, 255);
    picture->set(1, 0, 0, 255, 0, 255);
    picture->set(2, 0, 0, 0, 255, 255);
    picture->set(0, 1, 64, 64, 64, 128);
    Item item = box({1, 1, 3, 2}, {});
    item.buffer = picture;
    Shot shot = shoot(renderer, of({item}), 6, 6);
    CHECK((shot.at(1, 1) == std::array{255, 0, 0, 255}));
    CHECK((shot.at(2, 1) == std::array{0, 255, 0, 255}));
    CHECK((shot.at(3, 1) == std::array{0, 0, 255, 255}));
    CHECK((shot.at(1, 2) == std::array{64, 64, 64, 255}));
    CHECK((shot.at(2, 2) == std::array{0, 0, 0, 255}));
    CHECK((shot.at(4, 1) == std::array{0, 0, 0, 255}));

    picture->set(0, 0, 0, 0, 255, 255);
    shot = shoot(renderer, of({item}), 6, 6);
    CHECK((shot.at(1, 1) == std::array{0, 0, 255, 255}));

    item.color = {1, 1, 1, 1};
    shot = shoot(renderer, of({item}), 6, 6);
    NEAR(shot.at(1, 2)[0], 64 + 127, 1);
}

CASE("an opaque picture ignores its alpha")
{
    Renderer renderer(gpu());
    const auto picture = std::make_shared<Picture>(1, 1);
    picture->set(0, 0, 10, 20, 30, 0);
    picture->ignoreAlpha();
    Item item = box({0, 0, 2, 2}, {});
    item.buffer = picture;
    CHECK((shoot(renderer, of({item}), 2, 2, {1, 1, 1, 1}).at(0, 0) == std::array{10, 20, 30, 255}));
}

CASE("clips cut and round, also when nested")
{
    Renderer renderer(gpu());
    Item item = box({0, 0, 60, 60}, {1, 1, 1, 1});
    item.clip = 1;
    const Shot shot = shoot(renderer, of({item}, {{{10, 10, 40, 40}, {}, -1}, {{5, 20, 40, 40}, {10, 10, 10, 10}, 0}}), 60, 60);
    CHECK(shot.at(9, 30)[0] == 0 && shot.at(10, 35)[0] == 255);
    CHECK(shot.at(30, 19)[0] == 0 && shot.at(30, 20)[0] == 255);
    CHECK(shot.at(30, 49)[0] == 255 && shot.at(30, 50)[0] == 0);
    CHECK(shot.at(44, 20)[0] < 40 && shot.at(45, 30)[0] == 0);
}

CASE("dimming darkens what is behind")
{
    Renderer renderer(gpu());
    Item item = box({0, 0, 2, 4}, {});
    item.dim = 0.32f;
    const Shot shot = shoot(renderer, of({item}), 4, 4, {1, 1, 1, 1});
    NEAR(shot.at(0, 0)[0], 255 * 0.68, 1);
    CHECK(shot.at(3, 0)[0] == 255);
}

CASE("blurring one colour changes nothing")
{
    Renderer renderer(gpu());
    Item item = box({40, 40, 200, 120}, {});
    item.blur = 68;
    const Shot shot = shoot(renderer, of({item}), 300, 200, {0.5, 0.25, 0.75, 1});
    for (int y = 0; y < 200; y += 7) {
        for (int x = 0; x < 300; x += 7) {
            NEAR(shot.at(x, y)[0], 127.5, 1.6);
            NEAR(shot.at(x, y)[1], 63.75, 1.6);
            NEAR(shot.at(x, y)[2], 191.25, 1.6);
        }
    }
}

struct Plane {
    int width;
    int height;
    std::vector<double> data;

    Plane(int across, int along)
        : width(across)
        , height(along)
        , data(size_t(across) * along)
    {
    }
    double texel(int x, int y) const
    {
        return data[size_t(std::clamp(y, 0, height - 1)) * width + std::clamp(x, 0, width - 1)];
    }
    double at(double x, double y) const
    {
        const double left = std::floor(x - 0.5);
        const double top = std::floor(y - 0.5);
        const double right = x - 0.5 - left;
        const double low = y - 0.5 - top;
        const int column = int(left);
        const int row = int(top);
        return (texel(column, row) * (1 - right) + texel(column + 1, row) * right) * (1 - low)
            + (texel(column, row + 1) * (1 - right) + texel(column + 1, row + 1) * right) * low;
    }
    template<typename Fill>
    void each(Fill fill)
    {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                double &here = data[size_t(y) * width + x];
                here = fill(x + 0.5, y + 0.5, here);
            }
        }
    }
};

static constexpr double seventh = 360.0 / 7;
static constexpr double androidDirections[] = {0, seventh, 2 * seventh, 3 * seventh, 3 * seventh + 180, 5 * seventh, seventh + 180};

static Plane androidBlur(const Plane &picture, double radius)
{
    const Kawase kawase(radius);
    const auto smaller = [](int size, int scale) {
        return (size + scale - 1) / scale;
    };
    std::vector<Plane> levels;
    levels.emplace_back(smaller(picture.width, 4), smaller(picture.height, 4));
    levels[0].each([&](double x, double y, double) {
        double sum = 0;
        for (const double dx : {-0.25, 0.25}) {
            for (const double dy : {-0.25, 0.25}) {
                sum += picture.at((x + dx) * 4, (y + dy) * 4);
            }
        }
        return sum / 4;
    });
    for (int i = 0; i < kawase.passes; ++i) {
        const Plane from = levels[i];
        levels.emplace_back(smaller(picture.width, 8 << i), smaller(picture.height, 8 << i));
        levels.back().each([&](double x, double y, double) {
            double sum = 4 * from.at(x * 2, y * 2);
            for (const double dx : {-0.5, 0.5}) {
                for (const double dy : {-0.5, 0.5}) {
                    sum += from.at((x + dx) * 2, (y + dy) * 2);
                }
            }
            return sum / 8;
        });
    }
    for (int i = kawase.passes - 1; i >= 0; --i) {
        const Plane &from = levels[i + 1];
        levels[i].each([&](double x, double y, double before) {
            double sum = from.at(x / 2, y / 2);
            for (const double degrees : androidDirections) {
                const double angle = degrees * M_PI / 180;
                sum += from.at((x + std::cos(angle) * kawase.step) / 2, (y + std::sin(angle) * kawase.step) / 2);
            }
            return before * (1 - kawase.alpha[i]) + sum / 8 * kawase.alpha[i];
        });
    }
    return levels[0];
}

CASE("blur gives the numbers of the Android filter and stays inside its shape")
{
    Renderer renderer(gpu());
    for (const float radius : {8.0f, 20.0f, 68.0f, 102.0f}) {
        Item glass = box({100, 100, 600, 200}, {}, {24, 24, 24, 24});
        glass.blur = radius;
        const Shot shot = shoot(renderer, of({box({400, 0, 400, 150}, {1, 1, 1, 1}), box({180, 160, 90, 400}, {1, 1, 1, 1}), glass}), 800, 400);
        CHECK(shot.at(399, 50)[0] == 0 && shot.at(400, 50)[0] == 255);
        CHECK(shot.at(99, 200)[0] == 0 && shot.at(500, 301)[0] == 0 && shot.at(200, 301)[0] == 255);
        CHECK(shot.at(101, 101)[0] == 0 && shot.at(698, 101)[0] == 255);

        const double reach = std::max(64.0, Kawase(radius).reach());
        const int left = std::max(0, int(std::floor((100 - reach) / 32)) * 32);
        const int top = left;
        Plane picture(std::min(800, int(std::ceil((700 + reach) / 32)) * 32) - left, std::min(400, int(std::ceil((300 + reach) / 32)) * 32) - top);
        picture.each([&](double x, double y, double) {
            const double across = x + left;
            const double along = y + top;
            return (across > 400 && along < 150) || (across > 180 && across < 270 && along > 160) ? 1.0 : 0.0;
        });
        const Plane wanted = androidBlur(picture, radius);
        const double strength = std::min(1.0, radius / 10.0);
        double worst = 0;
        for (int y = 126; y < 274; ++y) {
            for (int x = 126; x < 674; ++x) {
                const double behind = picture.texel(x - left, y - top);
                const double value = wanted.at((x + 0.5 - left) / 4, (y + 0.5 - top) / 4) * strength + behind * (1 - strength);
                worst = std::max(worst, std::abs(value * 255 - shot.at(x, y)[0]));
            }
        }
        std::cerr << "     radius " << radius << ": largest difference " << worst << " of 255\n";
        CHECK(worst < 1.6);
    }
}

CASE("zoom shrinks what is behind towards the middle")
{
    Renderer renderer(gpu());
    Item glass = box({0, 0, 400, 400}, {});
    glass.blur = 12;
    glass.zoom = 0.5;
    const Shot shot = shoot(renderer, of({box({250, 0, 150, 400}, {1, 1, 1, 1}), glass}), 400, 400);
    CHECK(shot.at(200, 200)[0] < 10);
    NEAR(shot.at(225, 200)[0], 127, 30);
    CHECK(shot.at(260, 200)[0] > 245 && shot.at(330, 200)[0] > 245);
    CHECK(shot.at(395, 200)[0] < 10);
}

CASE("panes say where a layer has glass")
{
    Renderer renderer(gpu());
    Item glass = box({100, 100, 200, 200}, {});
    glass.blur = 40;
    const Item edge = box({200, 0, 200, 400}, {1, 1, 1, 1});
    const Shot whole = shoot(renderer, of({edge, glass}), 400, 400);
    glass.panes = {{110, 110, 180, 20}, {150, 130, 100, 40}, {380, 100, 40, 40}};
    const Shot parts = shoot(renderer, of({edge, glass}), 400, 400);
    for (int y = 90; y < 310; ++y) {
        for (int x = 90; x < 400; ++x) {
            const bool inside = (x >= 110 && x < 290 && y >= 110 && y < 130) || (x >= 150 && x < 250 && y >= 130 && y < 170);
            CHECK(parts.at(x, y)[0] == (inside ? whole.at(x, y)[0] : x < 200 ? 0 : 255));
        }
    }
    CHECK(whole.at(199, 120)[0] > 100 && whole.at(200, 120)[0] < 155);
}

CASE("glass looks the same wherever it stands on the screen")
{
    Renderer renderer(gpu());
    std::vector<Item> items;
    for (int i = 0; i < 40; ++i) {
        items.push_back(box({float(i * 37 % 700), float(i * 91 % 380), 23, 17}, {float(i % 3) / 2, float(i % 5) / 4, float(i % 7) / 6, 1}));
    }
    Item glass = box({310, 170, 120, 90}, {});
    glass.blur = 34;
    items.push_back(glass);
    const Shot one = shoot(renderer, of(items), 800, 480);
    items.back().rect = {317, 175, 120, 90};
    const Shot other = shoot(renderer, of(items), 800, 480);
    int worst = 0;
    for (int y = 175; y < 260; ++y) {
        for (int x = 317; x < 430; ++x) {
            worst = std::max(worst, std::abs(int(one.at(x, y)[1]) - int(other.at(x, y)[1])));
        }
    }
    CHECK(worst == 0);
}

CASE("textures of dead buffers go away")
{
    Renderer renderer(gpu());
    for (int i = 0; i < 50; ++i) {
        const auto picture = std::make_shared<Picture>(1, 1);
        picture->set(0, 0, uint8_t(i * 5), 0, 0, 255);
        Item item = box({0, 0, 1, 1}, {});
        item.buffer = picture;
        CHECK(shoot(renderer, of({item}), 1, 1).at(0, 0)[0] == i * 5);
    }
}

CASE("shared textures are reused with fresh pixels and idle pool entries expire")
{
    Loop loop;
    Renderer renderer(gpu(), &loop);
    Item item = box({0, 0, 16, 16}, {});
    auto picture = std::make_shared<Picture>(16, 16);
    item.buffer = picture;
    picture->set(0, 0, 255, 0, 0, 255);
    CHECK((shoot(renderer, of({item}), 16, 16).at(0, 0) == std::array<int, 4>{255, 0, 0, 255}));
    picture.reset();
    item.buffer.reset();
    shoot(renderer, of({}), 16, 16);
    CHECK(renderer.freeTextureCount() == 1 && renderer.freeTextureBytes() == 16 * 16 * 4);

    auto replacement = std::make_shared<Picture>(16, 16);
    replacement->set(0, 0, 0, 0, 255, 255);
    item.buffer = replacement;
    CHECK((shoot(renderer, of({item}), 16, 16).at(0, 0) == std::array<int, 4>{0, 0, 255, 255}));
    CHECK(renderer.freeTextureCount() == 0);
    replacement.reset();
    item.buffer.reset();
    shoot(renderer, of({}), 16, 16);
    CHECK(renderer.freeTextureCount() == 1);
    const auto deadline = monotonicNow() + 5500000000;
    while (renderer.freeTextureCount() && monotonicNow() < deadline) {
        loop.turn(deadline - monotonicNow());
    }
    CHECK(renderer.freeTextureCount() == 0 && renderer.freeTextureBytes() == 0);
}

CASE("of a picture that follows another only the changed parts are sent to the GPU")
{
    Renderer renderer(gpu());
    Item item = box({0, 0, 32, 32}, {});
    auto first = std::make_shared<Picture>(32, 32);
    first->set(5, 5, 255, 0, 0, 255);
    item.buffer = first;
    shoot(renderer, of({item}), 32, 32);
    CHECK(renderer.uploadedBytes() == 32 * 32 * 4);
    auto second = std::make_shared<Picture>(32, 32);
    second->set(5, 5, 0, 0, 255, 255);
    second->set(20, 21, 0, 255, 0, 255);
    second->follow(first, Box{20, 20, 24, 22});
    first.reset();
    item.buffer = second;
    const Shot shot = shoot(renderer, of({item}), 32, 32);
    CHECK(renderer.uploadedBytes() == 32 * 32 * 4 + 4 * 2 * 4);
    CHECK((shot.at(5, 5) == std::array<int, 4>{255, 0, 0, 255}) && (shot.at(20, 21) == std::array<int, 4>{0, 255, 0, 255}));
    auto third = std::make_shared<Picture>(32, 32);
    third->follow(second, Box{0, 0, 1, 1});
    item.buffer = third;
    const Shot kept = shoot(renderer, of({item}), 32, 32);
    CHECK(renderer.uploadedBytes() == 2 * 32 * 32 * 4 + 4 * 2 * 4);
    CHECK((kept.at(5, 5) == std::array<int, 4>{0, 0, 0, 255}));
}

CASE("the shared texture pool enforces count and byte limits")
{
    const auto fill = [](Renderer &renderer, uint32_t size, int count) {
        std::vector<Item> pictures;
        for (int i = 0; i < count; ++i) {
            Item item = box({0, 0, 4, 4}, {});
            item.buffer = std::make_shared<Picture>(size, size);
            pictures.push_back(std::move(item));
        }
        shoot(renderer, of(pictures), 4, 4);
        pictures.clear();
        shoot(renderer, of({}), 4, 4);
    };
    Renderer small(gpu());
    fill(small, 16, 10);
    CHECK(small.freeTextureCount() == 8 && small.freeTextureBytes() == 8 * 16 * 16 * 4);

    Renderer large(gpu());
    fill(large, 2048, 5);
    CHECK(large.freeTextureCount() == 4 && large.freeTextureBytes() == 64 * 1024 * 1024);
}

namespace
{
constexpr Rect frameAt{70, 60, 110, 90};
constexpr float spread = 40;
constexpr double rounding = 0.5 + 0.5 * 0.8 + 0.5;

double settled(double colour, double alpha)
{
    if (alpha <= 0 || alpha >= 1) {
        return colour;
    }
    const double light = std::pow(colour / alpha, 2.2) - 0.0024563 * (1 - alpha) / alpha;
    return std::pow(std::max(light, 0.0), 1 / 2.2) * alpha;
}

struct Expected {
    double radius;
    double line;
    double lineAlpha;
    double reach;
    double shade;

    double shadeFrom(double x, double y, double centreX, double centreY) const
    {
        const double t = std::clamp(1 - std::hypot(x - centreX, y - centreY) / reach, 0.0, 1.0);
        return shade * t * t / (2 * (t * t - t) + 1);
    }
    double shadeAt(double x, double y) const
    {
        const double inner = radius + std::sqrt(reach);
        const double width = frameAt.width;
        const double height = frameAt.height;
        const double nearX = x < inner ? inner : x > width - inner ? width - inner : x;
        if (y < inner) {
            return shadeFrom(x, y, nearX, inner);
        }
        return shadeFrom(x, y, nearX, y > height - radius ? height - radius : y);
    }
    double value(double x, double y, double content, double alpha, double background) const
    {
        const double width = frameAt.width;
        const double height = frameAt.height;
        const double behind = background * (1 - shadeAt(x, y));
        if (x < 0 || y < 0 || x > width || y > height) {
            return x < -spread || y < -spread || x > width + spread || y > height + spread ? background : behind;
        }
        const double centreX = x < radius ? radius : x > width - radius ? width - radius : x;
        const double centreY = y < radius ? radius : y > height - radius ? height - radius : y;
        const bool side = centreX != x || centreY != y;
        const double distance = side ? std::hypot(x - centreX, y - centreY) : 0;
        const bool straight = x >= radius && x <= width - radius && std::min(y, height - y) >= line;
        const double lined = straight ? 0 : std::clamp(distance - radius + line + 0.5, 0.0, 1.0);
        const double outside = std::clamp(distance - radius + 0.5, 0.0, 1.0);
        const double plain = content * alpha;
        const double withLine = plain * (1 - lineAlpha) + lineAlpha;
        const double colour = plain + (withLine - plain) * lined;
        const double solid = alpha + (1 - alpha) * lined;
        const double whole = solid * (1 - outside) + shadeAt(x, y) * outside;
        return settled(colour * (1 - outside), whole) + background * (1 - whole);
    }
};

Look look(float corner, float line, float lineAlpha, float reach, float shade)
{
    return {corner, line, {1, 1, 1, lineAlpha}, reach, {0, 0, 0, shade}};
}

void place(Scene &scene, LayerId id, std::optional<LayerId> parent, const Rect &rect, const Color &color)
{
    scene.create(id);
    scene.apply({SetParent{id, parent}, SetProperty{id, Property::X, rect.x}, SetProperty{id, Property::Y, rect.y}, SetProperty{id, Property::Width, rect.width},
                 SetProperty{id, Property::Height, rect.height}, SetColor{id, color}},
                0);
}

void compare(const Shot &shot, const Expected &expected, double content, double alpha, double background)
{
    double worst = 0;
    std::array<int, 2> where{};
    for (int y = 0; y < shot.height; ++y) {
        for (int x = 0; x < shot.width; ++x) {
            const double wanted = expected.value(x + 0.5 - frameAt.x, y + 0.5 - frameAt.y, content, alpha, background) * 255;
            if (const double away = std::abs(shot.at(x, y)[1] - wanted); away > worst) {
                worst = away;
                where = {x, y};
            }
        }
    }
    if (worst > rounding) {
        std::cerr << "the worst pixel is " << where[0] << ' ' << where[1] << '\n';
    }
    NEAR(worst, 0, rounding);
}
}

CASE("the charging wave rises from the bottom, below the cursor, and is gone at its end")
{
    Renderer renderer(gpu());
    const auto at = [&](double time) {
        Frame frame = of({box({0, 0, 400, 300}, {0, 0, 0.4f, 1}), box({190, 280, 20, 20}, {0, 1, 0, 1})});
        frame.wave = effects::waveAt(time, {1, 0, 0, 1});
        frame.cursorAt = 1;
        return shoot(renderer, frame, 400, 300);
    };
    const Shot early = at(400);
    CHECK(std::abs(early.at(150, 295)[0] - 91) <= 2);
    CHECK(std::abs(early.at(150, 295)[2] - 65) <= 2);
    CHECK(early.at(200, 290)[0] == 0 && early.at(200, 290)[1] == 255);
    CHECK(early.at(10, 5)[0] == 0 && early.at(10, 5)[2] == 102);
    const Shot later = at(600);
    int ring = 0;
    for (int y = 0; y < 300; ++y) {
        for (int x = 0; x < 400; ++x) {
            ring += later.at(x, y)[0] > 72;
        }
    }
    CHECK(ring > 5000);
    CHECK(std::abs(later.at(200, 270)[0] - 64) <= 2);
    const Shot over = at(effects::rippleDuration);
    for (int y = 0; y < 300; y += 7) {
        for (int x = 0; x < 400; x += 7) {
            CHECK(over.at(x, y)[0] == 0);
        }
    }
}

CASE("the negative and the colour filters look like in KWin, and leave the cursor alone")
{
    struct Sample {
        std::array<int, 3> color;
        std::array<int, 3> red;
        std::array<int, 3> green;
        std::array<int, 3> blue;
        std::array<int, 3> negative;
    };
    Renderer renderer(gpu());
    const auto shown = [&](const std::array<int, 3> &color, const Tone &tone) {
        Frame frame = of({box({0, 0, 8, 8}, {color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, 1}), box({6, 6, 2, 2}, {0, 1, 0, 1})});
        frame.cursorAt = 1;
        frame.tone = tone;
        const Shot shot = shoot(renderer, frame, 8, 8);
        CHECK(shot.at(7, 7)[0] == 0 && shot.at(7, 7)[1] == 255 && shot.at(7, 7)[2] == 0);
        return shot.at(2, 2);
    };
    const auto same = [](const std::array<int, 4> &got, const std::array<int, 3> &wanted) {
        const bool good = std::abs(got[0] - wanted[0]) <= 2 && std::abs(got[1] - wanted[1]) <= 2 && std::abs(got[2] - wanted[2]) <= 2;
        if (!good) {
            std::cerr << got[0] << ' ' << got[1] << ' ' << got[2] << " is not " << wanted[0] << ' ' << wanted[1] << ' ' << wanted[2] << '\n';
        }
        return good;
    };
    for (const Sample &sample : {Sample{{53, 86, 111}, {53, 71, 98}, {53, 81, 101}, {53, 89, 0}, {202, 169, 143}},
                                 Sample{{185, 212, 237}, {185, 199, 223}, {185, 206, 225}, {185, 216, 140}, {70, 43, 18}},
                                 Sample{{145, 168, 182}, {145, 157, 170}, {145, 163, 172}, {145, 171, 91}, {110, 87, 73}},
                                 Sample{{204, 230, 255}, {204, 217, 241}, {204, 225, 243}, {204, 234, 163}, {51, 25, 0}}}) {
        CHECK(same(shown(sample.color, {helpFor(Weakness::Red, 1), false}), sample.red));
        CHECK(same(shown(sample.color, {helpFor(Weakness::Green, 1), false}), sample.green));
        CHECK(same(shown(sample.color, {helpFor(Weakness::Blue, 1), false}), sample.blue));
        CHECK(same(shown(sample.color, {helpFor(Weakness::Red, 0), false}), sample.color));
        CHECK(same(shown(sample.color, {std::nullopt, true}), sample.negative));
    }
    for (const auto &[before, after] : {std::pair{0, 251}, std::pair{5, 249}, std::pair{16, 239}, std::pair{255, 0}}) {
        NEAR(shown({before, before, before}, {std::nullopt, true})[1], after, 1);
    }
}

CASE("at night every colour is the one of KWin, and only where it is asked for")
{
    struct Known {
        std::array<int, 3> day;
        std::array<int, 3> night;
        std::array<int, 3> ember;
    };
    const std::vector<Known> known{{{53, 86, 111}, {64, 68, 63}, {71, 38, 3}},
                                   {{159, 203, 242}, {171, 159, 136}, {182, 88, 3}},
                                   {{14, 51, 75}, {30, 40, 43}, {38, 23, 3}},
                                   {{20, 25, 30}, {21, 19, 17}, {23, 11, 3}},
                                   {{192, 192, 192}, {192, 150, 105}, {192, 81, 1}}};
    constexpr int side = 8;
    const int width = side * int(known.size());
    std::vector<Item> items;
    for (size_t i = 0; i < known.size(); ++i) {
        const auto &[red, green, blue] = known[i].day;
        items.push_back(box({float(int(i) * side), 0, side, side}, {float(red) / 255, float(green) / 255, float(blue) / 255, 1}));
    }
    items.push_back(box({0, side, float(width), side}, {1, 1, 1, 0.5f}));
    const Frame frame = of(std::move(items));
    Renderer renderer(gpu());
    const Texture target(width, side * 2, GL_RGBA8);
    const auto read = [&] {
        Shot shot{width, side * 2, std::vector<uint8_t>(size_t(width) * side * 2 * 4)};
        glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer());
        glReadPixels(0, 0, width, side * 2, GL_RGBA, GL_UNSIGNED_BYTE, shot.data.data());
        return shot;
    };
    renderer.draw(frame, target.framebuffer(), width, side * 2, {0, 0, 0, 0});
    const Region left = Box{0, 0, side, side};
    renderer.tint(target.framebuffer(), width, side * 2, warmGains(3500), &left);
    const Shot part = read();
    CHECK(part.at(4, 4)[0] > 60);
    CHECK(std::abs(part.at(side + 4, 4)[0] - 159) <= 1 && std::abs(part.at(4, side + 4)[1] - 128) <= 1);
    renderer.draw(frame, target.framebuffer(), width, side * 2, {0, 0, 0, 0});
    renderer.tint(target.framebuffer(), width, side * 2, warmGains(3500));
    const Shot whole = read();
    CHECK(whole.at(4, 4) == part.at(4, 4));
    for (size_t i = 0; i < known.size(); ++i) {
        const auto seen = whole.at(int(i) * side + 4, 4);
        for (size_t channel = 0; channel < 3; ++channel) {
            CHECK(std::abs(seen[channel] - known[i].night[channel]) <= 1);
        }
        CHECK(seen[3] == 255);
    }
    renderer.draw(frame, target.framebuffer(), width, side * 2, {0, 0, 0, 0});
    renderer.tint(target.framebuffer(), width, side * 2, warmGains(1500));
    const Shot ember = read();
    for (size_t i = 0; i < known.size(); ++i) {
        for (size_t channel = 0; channel < 3; ++channel) {
            CHECK(std::abs(ember.at(int(i) * side + 4, 4)[channel] - known[i].ember[channel]) <= 1);
        }
    }
    const auto glass = whole.at(4, side + 4);
    CHECK(std::abs(glass[3] - 128) <= 1 && std::abs(glass[0] - 128) <= 1 && std::abs(glass[1] - 100) <= 1 && std::abs(glass[2] - 70) <= 1);
}

CASE("one window can be turned into its negative")
{
    Renderer renderer(gpu());
    Item turned = box({0, 0, 4, 8}, {53 / 255.0f, 86 / 255.0f, 111 / 255.0f, 1});
    turned.negative = true;
    Frame frame = of({turned, box({4, 0, 4, 8}, {53 / 255.0f, 86 / 255.0f, 111 / 255.0f, 1})});
    const Shot shot = shoot(renderer, frame, 8, 8);
    NEAR(shot.at(1, 1)[0], 202, 1);
    CHECK(shot.at(6, 1)[0] == 53);
    frame.tone.negative = true;
    const Shot both = shoot(renderer, frame, 8, 8);
    NEAR(both.at(1, 1)[0], 53, 2);
    NEAR(both.at(6, 1)[0], 202, 1);
}

CASE("the lens enlarges the picture smoothly and the cursor with it")
{
    Renderer renderer(gpu());
    Frame frame = of({box({0, 0, 4, 8}, {1, 0, 0, 1}), box({4, 0, 4, 8}, {0, 0, 1, 1}), box({5, 2, 1, 1}, {0, 1, 0, 1})});
    frame.cursorAt = 2;
    frame.room = {8, 8};
    frame.lens.zoom = 4;
    frame.lens.shift = {-12, -4};
    const Shot shot = shoot(renderer, frame, 8, 8);
    CHECK(shot.at(0, 0)[0] == 255 && shot.at(1, 0)[0] == 255);
    NEAR(shot.at(2, 0)[0], 223, 2);
    NEAR(shot.at(3, 0)[0], 159, 2);
    NEAR(shot.at(4, 0)[2], 159, 2);
    CHECK(shot.at(7, 0)[2] == 255 && shot.at(7, 0)[1] == 0);
    frame.lens.shift = {-16, -4};
    const Shot moved = shoot(renderer, frame, 8, 8);
    CHECK(moved.at(3, 4)[1] == 0 && moved.at(4, 4)[1] == 255 && moved.at(7, 7)[1] == 255 && moved.at(4, 3)[1] == 0);
    frame.lens.pointer = LensPointer::Kept;
    const Shot kept = shoot(renderer, frame, 8, 8);
    CHECK(kept.at(4, 4)[1] == 255 && kept.at(5, 4)[1] == 0);
    frame.lens.pointer = LensPointer::Hidden;
    CHECK(shoot(renderer, frame, 8, 8).at(4, 4)[1] == 0);
    frame.lens = {4, {4, 0}, true};
    const Shot grid = shoot(renderer, frame, 8, 8);
    CHECK(grid.at(1, 1)[0] == 0 && grid.at(1, 1)[3] == 255);
    CHECK(grid.at(5, 1)[0] == 255 && grid.at(6, 2)[0] == 255 && grid.at(4, 1)[0] == 255);
}

CASE("the pointer under the lens keeps hard pixels, its soft edge counts twice")
{
    Renderer renderer(gpu());
    const auto image = std::make_shared<Picture>(2, 1);
    image->set(0, 0, 255, 255, 255, 255);
    image->set(1, 0, 128, 128, 128, 128);
    Item pointer = box({2, 2, 2, 1}, {});
    pointer.buffer = image;
    Frame frame = of({box({0, 0, 8, 8}, {0, 0, 0, 1}), pointer});
    frame.cursorAt = 1;
    frame.room = {8, 8};
    CHECK(shoot(renderer, frame, 8, 8).at(3, 2)[0] >= 120);
    frame.lens.zoom = 3;
    frame.lens.shift = {-6, -6};
    const Shot shot = shoot(renderer, frame, 8, 8);
    CHECK(shot.at(0, 0)[0] == 255 && shot.at(2, 2)[0] == 255 && shot.at(6, 0)[0] == 0 && shot.at(0, 3)[0] == 0);
    CHECK(shot.at(3, 0) == shot.at(5, 2));
    NEAR(shot.at(4, 1)[0], 64, 3);
    frame.lens = {};
    CHECK(shoot(renderer, frame, 8, 8).at(3, 2)[0] >= 120);
}

CASE("see-through colours lose the black point like in KWin")
{
    struct Sample {
        std::array<int, 4> buffer;
        std::array<int, 3> shown;
    };
    Renderer renderer(gpu());
    for (const Sample &sample : {Sample{{7, 20, 28, 213}, {3, 19, 27}}, Sample{{12, 20, 26, 236}, {11, 20, 26}}, Sample{{7, 9, 12, 255}, {7, 9, 12}}, Sample{{0, 0, 0, 82}, {0, 0, 0}}}) {
        Scene scene;
        const auto [red, green, blue, alpha] = sample.buffer;
        place(scene, 1, std::nullopt, {0, 0, 16, 16}, {float(red) / alpha, float(green) / alpha, float(blue) / alpha, alpha / 255.0f});
        scene.showAtTop(1);
        const Shot shot = shoot(renderer, scene.frame({{0, 0, 16, 16}, 1}, 0), 16, 16);
        for (int channel = 0; channel < 3; ++channel) {
            NEAR(shot.at(8, 8)[channel], sample.shown[channel], 0.6);
        }
    }
}

CASE("a window behind a dialog is as dark as in KWin")
{
    struct Sample {
        std::array<int, 3> before;
        std::array<int, 3> after;
    };
    Renderer renderer(gpu());
    for (const Sample &sample : {Sample{{11, 15, 17}, {3, 5, 6}}, Sample{{21, 26, 31}, {8, 10, 13}}, Sample{{27, 32, 37}, {10, 13, 15}}, Sample{{53, 66, 128}, {21, 26, 51}}, Sample{{185, 195, 200}, {74, 78, 80}}}) {
        Scene scene;
        const auto [red, green, blue] = sample.before;
        place(scene, 1, std::nullopt, {0, 0, 16, 16}, {red / 255.0f, green / 255.0f, blue / 255.0f, 1});
        scene.showAtTop(1);
        scene.setLight(1, 0.4f);
        const Shot shot = shoot(renderer, scene.frame({{0, 0, 16, 16}, 1}, 0), 16, 16);
        for (int channel = 0; channel < 3; ++channel) {
            NEAR(shot.at(8, 8)[channel], sample.after[channel], 1);
        }
    }
}

CASE("a window gets the corners, the line and the shadow of the effect")
{
    Renderer renderer(gpu());
    for (const double alpha : {1.0, 0.6}) {
        for (const float lit : {0.0f, 1.0f, 0.4f}) {
            Scene scene;
            place(scene, 1, std::nullopt, frameAt, {});
            place(scene, 2, 1, {-spread, -spread, frameAt.width + 2 * spread, frameAt.height + 2 * spread}, {0.3f, 0.6f, 0.9f, 0.1f});
            place(scene, 3, 1, {0, 0, frameAt.width, frameAt.height}, {0.2f, 0.25f, 0.3f, float(alpha)});
            scene.apply({SetOrder{2, -5}, SetInput{2, Rect{}}, SetLooks{1, Looks{look(9, 1, 0.1f, 30, 0.25f), look(12.6f, 1.05f, 0.16f, 500, 0.5f)}},
                         SetProperty{1, Property::Lit, lit}},
                        0);
            if (alpha < 1) {
                scene.apply({SetParent{2, std::nullopt}}, 0);
            }
            scene.showAtTop(1);
            const Frame frame = scene.frame({{0, 0, 250, 210}, 1}, 0);
            const auto mix = [&](double from, double to) {
                return from + (to - from) * lit;
            };
            const bool shadow = alpha == 1;
            const Expected expected{mix(9, 12.6), mix(1, 1.05), mix(0.1, 0.16), std::min(mix(30, 500), std::hypot(40.0, 40.0)), shadow ? mix(0.25, 0.5) : 0};
            compare(shoot(renderer, frame, 250, 210, {0.8f, 0.8f, 0.8f, 1}), expected, 0.25, alpha, 0.8);
        }
    }
}

CASE("a window made see-through keeps its line and shadow and gets dark like in KWin")
{
    struct Sample {
        double opacity;
        std::array<int, 3> inside;
        std::array<int, 3> line;
    };
    Renderer renderer(gpu());
    for (const Sample &sample : {Sample{1, {21, 26, 31}, {58, 62, 66}}, Sample{0.7, {70, 73, 75}, {52, 55, 59}}, Sample{0.4, {113, 118, 117}, {47, 48, 50}}}) {
        Scene scene;
        place(scene, 1, std::nullopt, frameAt, {});
        place(scene, 2, 1, {0, 0, frameAt.width, frameAt.height}, {21 / 255.0f, 26 / 255.0f, 31 / 255.0f, 1});
        scene.apply({SetLooks{1, Looks{look(12, 1, 0.16f, 0, 0), {}}}, SetProperty{1, Property::Alpha, float(sample.opacity)}}, 0);
        scene.showAtTop(1);
        const Shot shot = shoot(renderer, scene.frame({{0, 0, 250, 210}, 1}, 0), 250, 210, {188 / 255.0f, 188 / 255.0f, 180 / 255.0f, 1});
        for (int channel = 0; channel < 3; ++channel) {
            NEAR(shot.at(120, 100)[channel], sample.inside[channel], 2);
            NEAR(shot.at(70, 100)[channel], sample.line[channel], 2.5);
        }
    }
    Scene scene;
    place(scene, 1, std::nullopt, frameAt, {});
    place(scene, 2, 1, {-spread, -spread, frameAt.width + 2 * spread, frameAt.height + 2 * spread}, {0.3f, 0.6f, 0.9f, 0.1f});
    place(scene, 3, 1, {0, 0, frameAt.width, frameAt.height}, {0.2f, 0.25f, 0.3f, 1});
    scene.apply({SetOrder{2, -5}, SetInput{2, Rect{}}, SetLooks{1, Looks{look(9, 1, 0.1f, 30, 0.25f), {}}}, SetProperty{1, Property::Alpha, 0.6f}}, 0);
    scene.showAtTop(1);
    const Shot shot = shoot(renderer, scene.frame({{0, 0, 250, 210}, 1}, 0), 250, 210, {0.8f, 0.8f, 0.8f, 1});
    const Expected expected{9, 1, 0.1, 30, 0.25};
    for (const auto &[x, y] : {std::array{60, 100}, std::array{120, 50}, std::array{120, 60}, std::array{70, 100}, std::array{120, 100}}) {
        NEAR(shot.at(x, y)[1], expected.value(x + 0.5 - frameAt.x, y + 0.5 - frameAt.y, 0.25, 0.6, 0.8) * 255, rounding);
    }
}

CASE("a frame that goes up at a half leaves neither a gap nor a second shadow at the picture of its window")
{
    Renderer renderer(gpu());
    Scene scene;
    place(scene, 1, std::nullopt, {110, 110, 100, 80}, {});
    place(scene, 2, 1, {-40, -40, 180, 160}, {0, 0, 0, 0.1f});
    place(scene, 3, 1, {0, 0, 100, 80}, {0.2f, 0.25f, 0.3f, 1});
    scene.apply({SetOrder{2, -5}, SetLooks{1, Looks{look(12, 1, 0.16f, 50, 0.5f), {}}}}, 0);
    scene.showAtTop(1);
    const Frame frame = scene.frame({{0, 0, 300, 300}, 1.05f}, 0);
    CHECK((frame.bodies.at(0).rect == Rect{116, 116, 105, 84}) && (frame.items.back().rect == Rect{115, 115, 105, 84}));
    const Shot shot = shoot(renderer, frame, 300, 300, {0.8f, 0.8f, 0.8f, 1});
    NEAR(shot.at(168, 199)[0], 0.16 * 255, 1.5);
    NEAR(shot.at(220, 158)[0], 0.16 * 255, 1.5);
    NEAR(shot.at(168, 198)[2], 0.3 * 255, 7);
    NEAR(shot.at(168, 116)[0], (0.2 * 0.84 + 0.16) * 255, 1.5);
    for (const auto &[x, y, outX, outY] : {std::array{168, 115, 0, -1}, std::array{115, 158, -1, 0}, std::array{168, 200, 0, 1}, std::array{221, 158, 1, 0}}) {
        const int edge = shot.at(x, y)[0];
        const int next = shot.at(x + outX, y + outY)[0];
        CHECK(edge <= next && next - edge < 8);
    }
}

CASE("a shadow of separate strips is there on every side of a frame at a half")
{
    Renderer renderer(gpu());
    Scene scene;
    place(scene, 1, std::nullopt, {110, 110, 100, 80}, {});
    place(scene, 2, 1, {0, 80, 100, 40}, {0, 0, 0, 0.1f});
    place(scene, 3, 1, {100, 0, 40, 80}, {0, 0, 0, 0.1f});
    place(scene, 4, 1, {-40, 0, 40, 80}, {0, 0, 0, 0.1f});
    place(scene, 5, 1, {0, -40, 100, 40}, {0, 0, 0, 0.1f});
    place(scene, 6, 1, {0, 0, 100, 80}, {0.2f, 0.25f, 0.3f, 1});
    scene.apply({SetOrder{2, -5}, SetOrder{3, -4}, SetOrder{4, -3}, SetOrder{5, -2}, SetLooks{1, Looks{look(12, 1, 0.16f, 50, 0.5f), {}}}}, 0);
    scene.showAtTop(1);
    const Shot shot = shoot(renderer, scene.frame({{0, 0, 300, 300}, 1.05f}, 0), 300, 300, {0.8f, 0.8f, 0.8f, 1});
    for (const auto &[x, y, outX, outY] : {std::array{168, 114, 0, -1}, std::array{114, 158, -1, 0}, std::array{168, 201, 0, 1}, std::array{222, 158, 1, 0}}) {
        const int near = shot.at(x, y)[0];
        CHECK(near < 0.8 * 255 - 20 && shot.at(x + 25 * outX, y + 25 * outY)[0] > near);
    }
}

CASE("a window of several layers has one even line")
{
    Renderer renderer(gpu());
    Scene scene;
    place(scene, 1, std::nullopt, frameAt, {});
    place(scene, 2, 1, {0, 0, frameAt.width, 30}, {0.25f, 0.25f, 0.25f, 1});
    place(scene, 3, 1, {0, 30, frameAt.width, frameAt.height - 30}, {0.25f, 0.25f, 0.25f, 1});
    place(scene, 4, 1, {20, 0, 30, 30}, {0.25f, 0.25f, 0.25f, 0.5f});
    scene.apply({SetLooks{1, Looks{look(12, 1, 0.16f, 60, 0.5f), {}}}}, 0);
    scene.showAtTop(1);
    const Frame frame = scene.frame({{0, 0, 250, 210}, 1}, 0);
    CHECK(frame.items.size() == 3);
    compare(shoot(renderer, frame, 250, 210, {0.8f, 0.8f, 0.8f, 1}), {12, 1, 0.16, 1, 0}, 0.25, 1, 0.8);
}

CASE("where the own shadow of a window is empty nothing is drawn")
{
    Renderer renderer(gpu());
    Scene scene;
    place(scene, 1, std::nullopt, frameAt, {});
    place(scene, 2, 1, {-40, -40, 190, 170}, {});
    const auto shadow = std::make_shared<Picture>(190, 170);
    for (uint32_t y = 0; y < 170; ++y) {
        for (uint32_t x = 0; x < 95; ++x) {
            shadow->set(x, y, 0, 0, 0, 1);
        }
    }
    scene.apply({SetBuffer{2, shadow, 1}, SetLooks{1, Looks{look(12, 1, 0.16f, 60, 0.5f), {}}}}, 0);
    scene.showAtTop(1);
    const Shot shot = shoot(renderer, scene.frame({{0, 0, 250, 210}, 1}, 0), 250, 210, {1, 1, 1, 1});
    CHECK(shot.at(66, 100)[0] < 200);
    CHECK(shot.at(183, 100)[0] == 255);
    CHECK(shot.at(29, 100)[0] == 255);
}

CASE("glass inside a window stays within its corners")
{
    Renderer renderer(gpu());
    Scene scene;
    place(scene, 1, std::nullopt, frameAt, {});
    place(scene, 2, 1, {0, 0, frameAt.width, frameAt.height}, {0, 0, 0, 0});
    place(scene, 3, std::nullopt, {0, 0, 72, 210}, {1, 1, 1, 1});
    scene.apply({SetOrder{3, -1}, SetProperty{2, Property::Blur, 20}, SetLooks{1, Looks{look(20, 0, 0, 0, 0), {}}}}, 0);
    scene.showAtTop(3);
    scene.showAtTop(1);
    const Shot shot = shoot(renderer, scene.frame({{0, 0, 250, 210}, 1}, 0), 250, 210);
    CHECK(shot.at(73, 61)[0] == 0);
    CHECK(shot.at(73, 100)[0] > 60);
    CHECK(shot.at(70, 60)[0] == 255);
}

CASE("every card can share its memory, also one that does not name its layouts")
{
    using List = std::vector<uint64_t>;
    CHECK((modifiersToOffer({}, {}) == List{DRM_FORMAT_MOD_INVALID, DRM_FORMAT_MOD_LINEAR}));
    CHECK((modifiersToOffer({7, 8, 9}, {false, true, false}) == List{7, 9, DRM_FORMAT_MOD_INVALID}));
    CHECK((modifiersToOffer({7, DRM_FORMAT_MOD_INVALID}, {false, false}) == List{7, DRM_FORMAT_MOD_INVALID}));
    CHECK(modifiersToOffer({7}, {true}).empty());
    const std::vector<DmaFormat> offered{{1, 0, 7}, {1, 0, DRM_FORMAT_MOD_LINEAR}, {1, 0, DRM_FORMAT_MOD_INVALID},
                                         {2, 0, DRM_FORMAT_MOD_INVALID}, {2, 0, DRM_FORMAT_MOD_LINEAR}};
    CHECK((modifiersToAllocate(offered, 1) == List{7, DRM_FORMAT_MOD_LINEAR}));
    CHECK(modifiersToAllocate(offered, 2).empty());
}

CASE("what lies under a solid layer is left out")
{
    const Color solid{0.2f, 0.3f, 0.4f, 1};
    const Box screen{0, 0, 200, 100};
    const auto shares = [&](const Frame &frame) {
        return sharesOf(frame, Region(screen), 200, 100);
    };
    const Item floor = box({0, 0, 200, 100}, solid);

    Shares plain = shares(of({floor, box({50, 20, 60, 40}, solid)}));
    CHECK(plain.ground.empty());
    CHECK(plain.items[0].area() == 200 * 100 - 60 * 40);
    CHECK(!plain.items[0].contains(50, 20) && !plain.items[0].contains(109, 59));
    CHECK(plain.items[0].contains(49, 20) && plain.items[0].contains(110, 59));
    CHECK(plain.items[1].covers({50, 20, 110, 60}));

    Shares between = shares(of({floor, box({50.5f, 20.5f, 60, 40}, solid)}));
    CHECK(between.items[0].contains(50, 30) && between.items[0].contains(110, 30));
    CHECK(!between.items[0].contains(51, 21) && !between.items[0].contains(109, 59));

    Shares round = shares(of({floor, box({50, 20, 60, 40}, solid, {8, 8, 8, 8})}));
    CHECK(round.items[0].contains(50, 20) && round.items[0].contains(57, 27));
    CHECK(!round.items[0].contains(58, 20) && !round.items[0].contains(50, 28));

    Item thin = box({50, 20, 60, 40}, solid);
    thin.alpha = 0.9f;
    CHECK(shares(of({floor, thin})).items[0].area() == 200 * 100);
    CHECK(shares(of({floor, box({50, 20, 60, 40}, {0, 0, 0, 0.9f})})).items[0].area() == 200 * 100);

    const auto picture = std::make_shared<Picture>(6, 4);
    Item pictured = box({50, 20, 60, 40}, {0, 0, 0, 0});
    pictured.buffer = picture;
    CHECK(shares(of({floor, pictured})).items[0].area() == 200 * 100);
    picture->ignoreAlpha();
    CHECK(shares(of({floor, pictured})).items[0].area() == 200 * 100 - 60 * 40);

    Item clipped = box({50, 20, 60, 40}, solid);
    clipped.clip = 0;
    Shares cut = shares(of({floor, clipped}, {{{40, 10, 30, 80}, {}, -1}}));
    CHECK(!cut.items[0].contains(69, 30) && cut.items[0].contains(70, 30));
    clipped.clip = 1;
    Shares nested = shares(of({floor, clipped}, {{{40, 10, 30, 80}, {}, -1}, {{40, 10, 90, 25}, {}, 0}}));
    CHECK(!nested.items[0].contains(69, 34) && nested.items[0].contains(69, 35) && nested.items[0].contains(70, 30));

    Item glass = box({80, 30, 10, 10}, {1, 1, 1, 0.2f});
    glass.blur = 4;
    Shares seen = shares(of({floor, box({40, 10, 120, 80}, solid), glass}));
    CHECK(seen.items[1].covers({40, 10, 160, 90}));
    CHECK(seen.items[2].covers({80, 30, 90, 40}));
    Shares hidden = shares(of({floor, glass, box({40, 10, 120, 80}, solid)}));
    CHECK(hidden.items[1].empty());
    CHECK(hidden.items[0].area() == 200 * 100 - 120 * 80);
    Shares through = shares(of({floor, box({85, 32, 3, 3}, solid), glass, box({86, 0, 20, 100}, solid)}));
    CHECK(through.items[2].covers({80, 30, 86, 40}) && !through.items[2].contains(86, 35));
    CHECK(through.items[1].covers({85, 32, 88, 35}));

    Frame dressed = of({floor, box({50, 20, 60, 40}, solid)});
    dressed.bodies.push_back({{50, 20, 60, 40}, look(8, 1, 0.16f, 20, 0.5f)});
    dressed.items[1].body = 0;
    Shares window = shares(dressed);
    CHECK(window.items[0].contains(50, 20) && !window.items[0].contains(58, 20));
    CHECK(window.items[1].area() > 60 * 40);
    dressed.items[1].paint = Paint::Around;
    CHECK(shares(dressed).items[0].area() == 200 * 100);
}

CASE("the parts of a picture that are said to be opaque hide what lies under them")
{
    const Box screen{0, 0, 200, 100};
    const Item floor = box({0, 0, 200, 100}, {0, 0, 0, 1});
    const auto hides = [&](const Item &item, std::initializer_list<Box> holes) {
        Region left(screen);
        for (const Box &hole : holes) {
            left.take(hole);
        }
        const Region under = sharesOf(of({floor, item}), Region(screen), 200, 100).items[0];
        return under.area() == left.area() && std::ranges::all_of(left.boxes(), [&](const Box &piece) { return under.covers(piece); });
    };
    Item item = box({50, 20, 60, 40}, {0, 0, 0, 0});
    item.opaque = {{5, 5, 55, 40}, {20, 0, 30, 10}};
    CHECK(hides(item, {}));
    item.buffer = std::make_shared<Picture>(60, 40);
    CHECK(hides(item, {{55, 25, 105, 60}, {70, 20, 80, 30}}));
    item.corners = {8, 8, 8, 8};
    CHECK(hides(item, {{58, 25, 102, 60}, {55, 28, 105, 52}, {70, 20, 80, 30}}));
    item.corners = {};
    item.alpha = 0.5f;
    CHECK(hides(item, {}));
    item.alpha = 1;
    item.paint = Paint::Around;
    item.body = 0;
    Frame dressed = of({floor, item});
    dressed.bodies.push_back({item.rect, {}});
    CHECK(sharesOf(dressed, Region(screen), 200, 100).items[0].area() == 200 * 100);
    item.body = -1;
    item.paint = Paint::Whole;

    item.buffer = std::make_shared<Picture>(30, 20);
    item.opaque = {{0, 2, 10, 20}};
    CHECK(hides(item, {{50, 26, 68, 60}}));
    item.buffer = std::make_shared<Picture>(120, 80);
    item.part = {0.25f, 0.5f, 0.5f, 0.5f};
    item.opaque = {{40, 50, 200, 200}, {0, 0, 120, 39}};
    CHECK(hides(item, {{60, 30, 110, 60}}));
    item.part = {0, 0, 1, 1};
    item.buffer = std::make_shared<Picture>(60, 40);
    item.rect.x = 50.5f;
    item.opaque = {{5, 5, 55, 40}};
    CHECK(hides(item, {{57, 25, 104, 60}}));
    item.opaque = {{5, 5, 6, 40}};
    CHECK(hides(item, {}));
}

CASE("a picture drawn piece by piece is the picture drawn whole")
{
    constexpr int width = 240;
    constexpr int height = 180;
    std::mt19937 random(23);
    const auto below = [&random](int limit) {
        return static_cast<int>(random() % static_cast<unsigned>(limit));
    };
    const auto part = [&random] {
        return static_cast<float>(random() % 1000) / 999;
    };
    const auto place = [&] {
        const float across = float(below(280) - 30) + (below(2) ? 0.4f : 0);
        const float along = float(below(220) - 30) + (below(2) ? 0.7f : 0);
        return Rect{across, along, float(4 + below(75)), float(4 + below(60))};
    };
    const auto color = [&] {
        return Color{part(), part(), part(), below(3) ? 1 : part()};
    };
    const auto print = [&](Picture &picture) {
        for (uint32_t y = 0; y < picture.height(); ++y) {
            for (uint32_t x = 0; x < picture.width(); ++x) {
                const int alpha = 128 + below(128);
                picture.set(x, y, uint8_t(below(alpha)), uint8_t(below(alpha)), uint8_t(below(alpha)), uint8_t(alpha));
            }
        }
    };
    Renderer renderer(gpu());
    const Texture whole(width, height, GL_RGBA8);
    const auto read = [&](const Texture &from) {
        std::vector<uint8_t> data(size_t(width) * height * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, from.framebuffer());
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
        return data;
    };
    int partial = 0;
    for (const size_t count : {1, 2, 3}) {
        std::vector<Texture> screens;
        for (size_t i = 0; i < count; ++i) {
            screens.emplace_back(width, height, GL_RGBA8);
        }
        Damage damage;
        Sheet sheet{width, height, {0.1f, 0.2f, 0.3f, 1}, {1, 1, 1}};
        Frame frame;
        frame.items.push_back(box({0, 0, float(width), float(count == 2 ? height / 2 : height)}, {0.4f, 0.5f, 0.6f, 1}));
        frame.clips.push_back({{20, 15, 150, 100}, {20, 20, 20, 20}, -1});
        frame.clips.push_back({{50, 30, 170, 140}, {9, 0, 0, 9}, 0});
        frame.bodies.push_back({{30, 30, 100, 75}, look(12, 1, 0.16f, 40, 0.5f)});
        LayerId last = 0;
        std::vector<std::shared_ptr<Picture>> pictures;
        for (int i = 0; i < 6; ++i) {
            pictures.push_back(std::make_shared<Picture>(uint32_t(8 + below(40)), uint32_t(8 + below(40))));
            print(*pictures.back());
            if (i % 2) {
                pictures.back()->ignoreAlpha();
            }
        }
        for (int turn = 0; turn < 160; ++turn) {
            for (int steps = below(4); steps > 0; --steps) {
                const size_t at = 1 + size_t(below(std::max(1, int(frame.items.size()) - 1)));
                Item *item = at < frame.items.size() ? &frame.items[at] : nullptr;
                const int what = below(20);
                if (what < 3 || !item) {
                    if (frame.items.size() < 14) {
                        Item fresh = box(place(), color(), {part() * 20, part() * 20, part() * 20, part() * 20});
                        fresh.layer = ++last;
                        if (below(2)) {
                            fresh.buffer = pictures[size_t(below(6))];
                        }
                        fresh.clip = below(3) - 1;
                        if (below(5) == 0) {
                            fresh.blur = part() * 50;
                            fresh.color.alpha = 0.3f;
                            fresh.zoom = below(2) ? 1 : 0.9f;
                        }
                        if (below(4) == 0) {
                            fresh.body = 0;
                            fresh.paint = Paint(below(4));
                        }
                        frame.items.insert(frame.items.begin() + 1 + below(int(frame.items.size())), fresh);
                    }
                } else if (what < 5) {
                    frame.items.erase(frame.items.begin() + long(at));
                } else if (what < 9) {
                    item->rect = place();
                } else if (what == 9) {
                    item->alpha = part();
                } else if (what == 10) {
                    item->dim = part() / 2;
                } else if (what == 11) {
                    std::swap(*item, frame.items[1 + size_t(below(int(frame.items.size()) - 1))]);
                } else if (what == 12) {
                    print(*pictures[size_t(below(6))]);
                } else if (what == 13) {
                    item->buffer = pictures[size_t(below(6))];
                } else if (item->buffer && below(3)) {
                    const auto old = std::static_pointer_cast<Picture>(item->buffer);
                    const auto next = std::make_shared<Picture>(old->width(), old->height());
                    Region parts;
                    for (int spots = 1 + below(3); spots > 0; --spots) {
                        const int x = below(int(old->width()));
                        const int y = below(int(old->height()));
                        parts.add(Box{x, y, x + 1 + below(int(old->width()) - x), y + 1 + below(int(old->height()) - y)});
                    }
                    print(*next);
                    if (old->pixels()->opaque) {
                        next->ignoreAlpha();
                    }
                    for (uint32_t y = 0; y < old->height(); ++y) {
                        for (uint32_t x = 0; x < old->width(); ++x) {
                            if (!parts.contains(int(x), int(y))) {
                                next->copy(*old, x, y);
                            }
                        }
                    }
                    if (below(6)) {
                        next->follow(old, parts);
                    }
                    item->buffer = next;
                } else if (what == 14 && below(2)) {
                    frame.clips[size_t(below(2))].rect = {float(below(50)), float(below(50)), float(100 + below(100)), float(50 + below(100))};
                } else if (what == 15) {
                    frame.bodies[0].rect = {float(below(60)), float(below(40)), float(90 + below(80)), float(80 + below(60))};
                    frame.bodies[0].core = frame.bodies[0].rect;
                } else if (what == 16 && below(6) == 0) {
                    sheet.gains = below(2) ? Gains{1, 1, 1} : Gains{1, 0.8f, 0.6f};
                } else if (what == 17 && below(6) == 0) {
                    frame.tone.negative = !frame.tone.negative;
                } else if (what == 18) {
                    item->negative = !item->negative;
                } else if (what == 19) {
                    item->clip = below(3) - 1;
                }
            }
            const Texture &screen = screens[size_t(turn) % count];
            const Region region = damage.next(frame, sheet, turn < int(count) ? 0 : int(count));
            renderer.draw(frame, screen.framebuffer(), width, height, sheet.background, &region);
            renderer.draw(frame, whole.framebuffer(), width, height, sheet.background);
            if (sheet.gains != Gains{1, 1, 1}) {
                renderer.tint(screen.framebuffer(), width, height, sheet.gains, &region);
                renderer.tint(whole.framebuffer(), width, height, sheet.gains);
            }
            partial += !region.covers({0, 0, width, height});
            if (read(screen) != read(whole)) {
                check::fail(__FILE__, __LINE__, "piece by piece differs in turn " + std::to_string(turn) + " with " + std::to_string(count) + " buffers");
                break;
            }
        }
    }
    CHECK(partial > 130);
}

CHECK_MAIN
