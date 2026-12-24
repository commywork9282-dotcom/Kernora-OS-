// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cover.h"
#include "room.h"

#include <array>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
constexpr int64_t today = 1800000000000;
using Bytes = std::vector<std::byte>;

void put(Bytes &bytes, size_t at, uint32_t value, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        bytes.at(at + i) = std::byte(value >> (i * 8));
    }
}

Bytes bitmap(int width, int height, int bits = 24)
{
    const size_t stride = (size_t(width) * bits / 8 + 3) / 4 * 4;
    const size_t rows = size_t(std::abs(height));
    Bytes bytes(54 + stride * rows);
    put(bytes, 0, 0x4d42, 2);
    put(bytes, 10, 54, 4);
    put(bytes, 14, 40, 4);
    put(bytes, 18, uint32_t(width), 4);
    put(bytes, 22, uint32_t(height), 4);
    put(bytes, 26, 1, 2);
    put(bytes, 28, uint32_t(bits), 2);
    for (size_t row = 0; row < rows; ++row) {
        for (size_t x = 0; x < size_t(width); ++x) {
            const size_t y = height > 0 ? rows - 1 - row : row;
            put(bytes, 54 + row * stride + x * bits / 8, uint32_t(x << 16 | y << 8 | 7), 3);
        }
    }
    return bytes;
}

std::array<int, 4> pixel(const Buffer &picture, size_t x, size_t y)
{
    const std::byte *at = picture.pixels()->data.data() + y * picture.pixels()->stride + x * 4;
    return {int(at[2]), int(at[1]), int(at[0]), int(at[3])};
}

struct Left {
    Left()
    {
        std::string name = (std::filesystem::temp_directory_path() / "covers-XXXXXX").string();
        CHECK(mkdtemp(name.data()));
        root = name;
        std::filesystem::create_directory(root / "pictures");
        std::filesystem::create_directory(root / "runtime");
    }
    ~Left()
    {
        std::filesystem::remove_all(root);
    }
    std::filesystem::path picture(const std::string &name, int64_t changed = today - 2000, const Bytes &bytes = bitmap(5, 3))
    {
        const auto path = root / "pictures" / name;
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
        chmod(path.c_str(), 0644);
        date(path, changed);
        return path;
    }
    static void date(const std::filesystem::path &path, int64_t changed)
    {
        const timespec at{changed / 1000, changed % 1000 * 1000000};
        const timespec both[] = {at, at};
        CHECK(utimensat(AT_FDCWD, path.c_str(), both, 0) == 0);
    }
    void opened(int64_t when) const
    {
        std::ofstream(root / "runtime/kernora-login") << "[Login]\nopened=" << when << '\n';
    }
    std::vector<Cover> take(int64_t now = today, uint32_t owner = getuid()) const
    {
        return takeCovers({(root / "pictures").string(), (root / "runtime").string(), owner, now});
    }
    std::filesystem::path root;
};

std::vector<Cover> covers(std::initializer_list<Point> places, int width = 480, int height = 270)
{
    std::vector<Cover> made;
    for (const Point &at : places) {
        made.push_back({at, bitmapFrom(bitmap(width, height))});
    }
    return made;
}

struct Covered : Room {
    Covered()
    {
        desktop.theatre().furnish({.speed = [this] { return speed; },
                                   .colour = [](bool) { return Color{}; },
                                   .pinned = [](const std::vector<std::string> &) { return false; },
                                   .keepFrames = [](const std::string &) { },
                                   .corner = [] { return effects::usualCorner; }});
    }
    std::vector<Item> shown()
    {
        std::vector<Item> found;
        for (const auto &[name, screen] : desktop.screens()) {
            const Frame frame = desktop.scene().frame({screen.area, screen.scale}, now, [this](LayerId id) { return desktop.sight(id); });
            for (const Item &item : frame.items) {
                if (item.buffer && item.buffer->width() == 480 && !item.rect.intersected({0, 0, screen.area.width * screen.scale, screen.area.height * screen.scale}).empty()) {
                    found.push_back(item);
                }
            }
            desktop.coverGone(frame.finished);
        }
        return found;
    }
    double speed = 1;
};
}

CASE("a picture of the greeter is read whatever way it is stored")
{
    for (const auto &[height, bits] : {std::pair{3, 24}, std::pair{-3, 24}, std::pair{3, 32}, std::pair{-3, 32}}) {
        const auto picture = bitmapFrom(bitmap(5, height, bits));
        CHECK(picture && picture->width() == 5 && picture->height() == 3 && picture->pixels()->opaque);
        CHECK((pixel(*picture, 0, 0) == std::array{0, 0, 7, 255}));
        CHECK((pixel(*picture, 4, 0) == std::array{4, 0, 7, 255}));
        CHECK((pixel(*picture, 3, 2) == std::array{3, 2, 7, 255}));
    }
}

CASE("a broken picture is refused")
{
    const Bytes good = bitmap(5, 3);
    CHECK(bitmapFrom(good));
    for (size_t length = 0; length < good.size(); ++length) {
        CHECK(!bitmapFrom(std::span(good).first(length)));
    }
    for (const auto &[at, value, count] : {std::tuple{0, 0x4142u, 2}, std::tuple{10, 0u, 4}, std::tuple{10, 0xffffffffu, 4}, std::tuple{10, 55u, 4}, std::tuple{14, 12u, 4}, std::tuple{18, 0u, 4},
                                           std::tuple{18, 0xffffffffu, 4}, std::tuple{18, 0x7fffffffu, 4}, std::tuple{18, 6u, 4}, std::tuple{22, 0u, 4}, std::tuple{22, 0x80000000u, 4},
                                           std::tuple{22, 4u, 4}, std::tuple{22, 4097u, 4}, std::tuple{26, 0u, 2}, std::tuple{28, 16u, 2}, std::tuple{28, 32u, 2}, std::tuple{30, 1u, 4}}) {
        Bytes bad = good;
        put(bad, size_t(at), value, size_t(count));
        CHECK(!bitmapFrom(bad));
    }
}

CASE("the pictures of this login are taken once, from the top left on")
{
    Left left;
    CHECK(left.take().empty());
    left.picture("1920_0.bmp");
    left.picture("0_0.bmp", today - 1500);
    left.picture("-1280_200.bmp");
    left.opened(today - 1000);
    const auto taken = left.take();
    CHECK(taken.size() == 3 && taken[0].at.x == 0 && taken[1].at.x == 1920 && taken[2].at.x == -1280 && taken[2].at.y == 200);
    CHECK(left.take().empty());
    std::string stamp;
    std::ifstream(left.root / "runtime/kernora-cover") >> stamp;
    CHECK(stamp == std::to_string(today - 1500));
    left.picture("0_0.bmp", today + 5000);
    CHECK(left.take(today + 6000).size() == 3);
}

CASE("pictures of another login, of others or with other names stay unused")
{
    Left left;
    left.picture("0_0.bmp", today - 21000);
    CHECK(left.take().empty());
    left.opened(today - 5000);
    CHECK(left.take(today, getuid() + 1).empty());
    CHECK(left.take().size() == 1);
    left.picture("0_0.bmp", today - 26000);
    CHECK(left.take().empty());
    left.picture("0_0.bmp", today + 2000);
    CHECK(left.take().empty());
    left.picture("0_0.bmp", today - 1000);
    left.opened(today - 31000);
    CHECK(left.take().empty());
    left.opened(today + 9000);
    chmod((left.root / "pictures/0_0.bmp").c_str(), 0646);
    CHECK(left.take().empty());
    std::filesystem::rename(left.root / "pictures/0_0.bmp", left.root / "elsewhere");
    chmod((left.root / "elsewhere").c_str(), 0644);
    std::filesystem::create_symlink(left.root / "elsewhere", left.root / "pictures/0_0.bmp");
    std::filesystem::create_directory(left.root / "pictures/1_1.bmp");
    CHECK(mkfifo((left.root / "pictures/2_2.bmp").c_str(), 0644) == 0);
    for (const char *name : {"0_0.png", "0.bmp", "0_.bmp", "_0.bmp", "0_0_0.bmp", "a_0.bmp", "100000_0.bmp", "0_0.bmp.bmp", " 0_0.bmp", "+1_0.bmp"}) {
        left.picture(name);
    }
    left.picture("3_3.bmp", today - 2000, Bytes(100));
    CHECK(left.take().empty());
    left.picture("4_4.bmp");
    CHECK(left.take().size() == 1);
}

CASE("the cover fills the screen until the first window, then it fades")
{
    Covered room;
    room.desktop.cover(covers({{0, 0}}));
    auto items = room.shown();
    CHECK(items.size() == 1 && (items[0].rect == Rect{0, 0, 1000, 800}) && items[0].alpha == 1);
    CHECK(std::abs(items[0].part.y) < 0.0001f && std::abs(items[0].part.height - 1) < 0.0001f && std::abs(items[0].part.width - 337.5f / 480) < 0.0001f);
    CHECK(std::abs(items[0].part.x - (1 - 337.5f / 480) / 2) < 0.0001f);

    Owner owner;
    room.now += 3000000000;
    const WindowId window = room.window(owner, room.layer(0, 0, 400, 300));
    CHECK(room.desktop.focused() == window);
    room.point(500, 400);
    CHECK(owner.count("enter") == 1);
    CHECK(room.shown().at(0).alpha == 1);
    room.now += 75000000;
    CHECK(std::abs(room.shown().at(0).alpha - 0.5f) < 0.01f);
    room.now += 76000000;
    room.shown();
    CHECK(room.shown().empty());
    room.desktop.cover(covers({{0, 0}}));
    CHECK(room.shown().size() == 1);
}

CASE("the cover leaves at once without animations and when the screen locks")
{
    Covered room;
    room.desktop.cover(covers({{0, 0}}));
    room.speed = 0;
    room.desktop.uncover();
    CHECK(room.shown().empty());
    room.speed = 2;
    room.desktop.cover(covers({{0, 0}}));
    room.desktop.uncover();
    room.now += 150000000;
    CHECK(std::abs(room.shown().at(0).alpha - 0.5f) < 0.01f);
    room.desktop.watchLock([](uint32_t) { });
    room.desktop.beginLock();
    CHECK(room.shown().empty());
    room.desktop.cover(covers({{0, 0}}));
    room.desktop.endLock();
    CHECK(room.shown().empty());
}

CASE("every screen has its own cover, found by its place or by its turn")
{
    Covered room;
    room.desktop.addScreen({2, {1000, 0, 1600, 900}, 1.5f, 60000});
    room.desktop.cover(covers({{0, 0}, {1000, 0}}));
    CHECK(room.shown().size() == 2);
    room.desktop.cover(covers({{0, 0}, {1920, 0}}));
    auto items = room.shown();
    CHECK(items.size() == 2 && (items[1].rect == Rect{0, 0, 2400, 1350}) && items[0].buffer != items[1].buffer);
    room.desktop.cover(covers({{1000, 0}}));
    items = room.shown();
    CHECK(items.size() == 1 && items[0].rect.width == 2400);
    room.desktop.cover(covers({{500, 0}}));
    CHECK(room.shown().empty());
    room.desktop.removeScreen(2);
    CHECK(room.shown().size() == 1);
    room.desktop.uncover();
    room.desktop.addScreen({3, {1000, 0, 1600, 900}, 1, 60000});
    CHECK(room.shown().empty());
}

CHECK_MAIN
