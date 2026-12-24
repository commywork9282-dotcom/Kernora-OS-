// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "cursor_press.h"
#include "server/desktop.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace kengine;

namespace
{
namespace files = std::filesystem;

std::string press;

class Shelf
{
public:
    Shelf()
    {
        std::string pattern = "/tmp/kengine-cursors-XXXXXX";
        CHECK(mkdtemp(pattern.data()));
        m_root = pattern;
        setenv("XCURSOR_PATH", pattern.c_str(), 1);
    }
    ~Shelf()
    {
        files::remove_all(m_root);
        unsetenv("XCURSOR_PATH");
    }
    void write(const files::path &path, const std::string &text)
    {
        files::create_directories((m_root / path).parent_path());
        std::ofstream(m_root / path, std::ios::binary) << text;
    }
    void drawing(const files::path &path, const std::string &color, int side = 32)
    {
        const std::string whole = std::to_string(side);
        write(path / "a.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + whole + "\" height=\"" + whole + "\"><rect width=\"" + whole + "\" height=\"" + whole + "\" fill=\"" + color
                                  + "\"/></svg>");
        write(path / "metadata.json", R"([{"filename":"a.svg","nominal_size":24,"hotspot_x":4.5,"hotspot_y":4}])");
    }
    void picture(const files::path &path, uint32_t nominal, uint32_t side, uint32_t pixel)
    {
        pictures(path, {{nominal, side}}, pixel);
    }
    void pictures(const files::path &path, const std::vector<std::pair<uint32_t, uint32_t>> &sizes, uint32_t pixel)
    {
        std::string text;
        const auto word = [&text](uint32_t value) {
            text.append(reinterpret_cast<const char *>(&value), 4);
        };
        const auto count = static_cast<uint32_t>(sizes.size());
        for (const uint32_t value : {0x72756358u, 16u, 0x10000u, count}) {
            word(value);
        }
        uint32_t at = 16 + 12 * count;
        for (const auto &[nominal, side] : sizes) {
            for (const uint32_t value : {0xfffd0002u, nominal, at}) {
                word(value);
            }
            at += 36 + side * side * 4;
        }
        for (const auto &[nominal, side] : sizes) {
            for (const uint32_t value : {36u, 0xfffd0002u, nominal, 1u, side, side, 6u, 2u, 50u}) {
                word(value);
            }
            for (uint32_t i = 0; i < side * side; ++i) {
                word(pixel);
            }
        }
        write(path, text);
    }
    const files::path &root() const
    {
        return m_root;
    }

private:
    files::path m_root;
};

uint32_t pixel(const CursorFrame &frame, uint32_t x, uint32_t y)
{
    const Pixels *pixels = frame.buffer->pixels();
    uint32_t value = 0;
    std::memcpy(&value, pixels->data.data() + y * pixels->stride + x * 4, 4);
    return value;
}

std::optional<CursorPictures> printed(const std::string &program, const CursorWish &wish, Nanoseconds patience)
{
    Loop loop;
    CursorPress machine(loop, program);
    std::optional<CursorPictures> result;
    machine.print(wish, [&result](CursorPictures pictures) {
        result = std::move(pictures);
    });
    const Nanoseconds until = monotonicNow() + patience;
    while (!result && monotonicNow() < until) {
        loop.turn(20000000);
    }
    return result;
}

constexpr Nanoseconds longWait = 20000000000;
constexpr Nanoseconds shortWait = 700000000;
constexpr uint32_t red = 0xffff0000;
constexpr uint32_t blue = 0xff0000ff;
constexpr uint32_t green = 0xff00ff00;

CASE("a theme of drawings is drawn exactly for the screen")
{
    Shelf shelf;
    shelf.drawing("t/cursors_scalable/default", "#ff0000");
    shelf.picture("t/cursors/default", 24, 24, blue);
    CursorTheme theme("t", 24);
    NEAR(pixel(*theme.at(1, 1.05f, 0), 3, 3), blue, 0);
    const auto wish = theme.wish(1.05f);
    CHECK(wish && wish->size == 24 && wish->drawings.size() == 1);
    CHECK(!theme.wish(1.05f));
    CHECK(theme.wish(2));
    auto pictures = printed(press, *wish, longWait);
    CHECK(pictures && pictures->size() == 1);
    theme.take(*wish, std::move(*pictures));
    const CursorFrame *frame = theme.at(1, 1.05f, 0);
    NEAR(frame->buffer->width(), 34u, 0);
    NEAR(frame->buffer->height(), 34u, 0);
    NEAR(pixel(*frame, 20, 20), red, 0);
    NEAR(frame->density, 1.05f, 0);
    NEAR(frame->hot.x, 4.5f, 0);
    NEAR(frame->hot.y, 4.0f, 0);
    NEAR(pixel(*theme.at(1, 2, 0), 3, 3), blue, 0);
    CursorTheme large("t", 48);
    const auto grown = large.wish(1);
    pictures = printed(press, *grown, longWait);
    large.take(*grown, std::move(*pictures));
    NEAR(large.at(1, 1, 0)->buffer->width(), 64u, 0);
    NEAR(large.at(1, 1, 0)->hot.x, 9.0f, 0);
}

CASE("the size of a picture is looked for without the fraction")
{
    Shelf shelf;
    shelf.pictures("t/cursors/default", {{24, 24}, {30, 32}, {36, 40}, {42, 48}}, blue);
    const auto width = [](uint32_t size, float scale) {
        CursorTheme theme("t", size);
        return theme.at(1, scale, 0)->buffer->width();
    };
    NEAR(width(32, 1.05f), 32u, 0);
    NEAR(width(34, 1.0f), 40u, 0);
    NEAR(width(40, 1.05f), 48u, 0);
    NEAR(width(24, 1.05f), 24u, 0);
    NEAR(width(26, 1.05f), 24u, 0);
}

CASE("shapes are looked for the way KWin does it")
{
    Shelf shelf;
    shelf.write("t/index.theme", "[Icon Theme]\nInherits=u,v\n");
    shelf.picture("t/cursors/left_ptr", 24, 10, blue);
    shelf.picture("u/cursors/left_ptr", 24, 11, blue);
    shelf.picture("v/cursors/default", 24, 12, blue);
    shelf.picture("v/cursors/hand2", 24, 13, blue);
    shelf.picture("v/cursors/closedhand", 24, 14, blue);
    CursorTheme theme("t", 24);
    NEAR(theme.at(1, 1, 0)->buffer->width(), 12u, 0);
    NEAR(theme.at(4, 1, 0)->buffer->width(), 13u, 0);
    NEAR(theme.at(resizeCursorShape(0), 1, 0)->buffer->width(), 14u, 0);
    NEAR(theme.at(33, 1, 0)->buffer->width(), 12u, 0);
    CHECK(!theme.wish(1));
    CursorTheme missing("nowhere", 48);
    CHECK(!missing.at(1, 1, 0));
    shelf.picture("breeze_cursors/cursors/default", 24, 15, blue);
    shelf.picture("breeze_cursors/cursors/wait", 48, 30, blue);
    CursorTheme other("nowhere", 48);
    NEAR(other.at(1, 1, 0)->buffer->width(), 15u, 0);
    NEAR(other.at(6, 1, 0)->density, 2.0f, 0);
    NEAR(other.at(6, 1, 0)->hot.x, 3.0f, 0);
}

CASE("drawn frames follow their delays")
{
    Shelf shelf;
    shelf.drawing("t/cursors_scalable/watch", "#ff0000");
    shelf.write("t/cursors_scalable/watch/b.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"><rect width=\"16\" height=\"16\" fill=\"#00ff00\"/></svg>");
    shelf.write("t/cursors_scalable/watch/metadata.json",
                R"([{"filename":"a.svg","nominal_size":24,"hotspot_x":1,"hotspot_y":1,"delay":30},{"filename":"b.svg","nominal_size":24,"hotspot_x":2,"hotspot_y":2,"delay":70}])");
    files::create_directory_symlink("watch", shelf.root() / "t/cursors_scalable/wait");
    CursorTheme theme("t", 24);
    const auto wish = theme.wish(1);
    CHECK(wish && wish->drawings.size() == 1);
    auto pictures = printed(press, *wish, longWait);
    CHECK(pictures);
    theme.take(*wish, std::move(*pictures));
    NEAR(pixel(*theme.at(6, 1, 0), 5, 5), red, 0);
    CHECK(theme.animated());
    NEAR(pixel(*theme.at(6, 1, 29999999), 5, 5), red, 0);
    NEAR(pixel(*theme.at(6, 1, 30000000), 5, 5), green, 0);
    NEAR(theme.at(6, 1, 99999999)->buffer->width(), 16u, 0);
    NEAR(pixel(*theme.at(6, 1, 100000000), 5, 5), red, 0);
}

CASE("the pointer is drawn for the finest screen, wherever it is")
{
    Shelf shelf;
    shelf.drawing("t/cursors_scalable/default", "#ff0000");
    std::vector<float> asked;
    Desktop desktop([] { }, [] { return Nanoseconds{1}; });
    desktop.setCursorTheme("t", 24);
    desktop.setCursorPainter([&](const CursorWish &wish, const std::function<void(CursorPictures)> &done) {
        asked.push_back(wish.scale);
        auto pictures = printed(press, wish, longWait);
        CHECK(pictures);
        done(std::move(*pictures));
    });
    const auto side = [&] {
        const Frame frame = desktop.pointerPicture({{0, 0, 1000, 800}, 1});
        CHECK(!frame.items.empty() && frame.items.front().buffer);
        return frame.items.empty() ? 0 : frame.items.front().buffer->width();
    };
    desktop.addScreen({1, {0, 0, 1000, 800}, 1, 60000});
    desktop.pointerPlaced(1, 0.2f, 0.2f);
    CHECK((asked == std::vector<float>{1}) && side() == 32);
    desktop.addScreen({2, {1000, 0, 1000, 800}, 2, 60000});
    CHECK((asked == std::vector<float>{1, 2}));
    desktop.pointerPlaced(1, 0.1f, 0.2f);
    CHECK(side() == 64);
    desktop.removeScreen(2);
    desktop.pointerPlaced(1, 0.2f, 0.2f);
    CHECK(side() == 32);
    desktop.addScreen({1, {0, 0, 1000, 800}, 0.5f, 60000});
    CHECK((asked == std::vector<float>{1, 2}) && side() == 32);
}

CASE("bad drawings leave the pictures of the theme")
{
    Shelf shelf;
    shelf.drawing("t/cursors_scalable/default", "#ff0000");
    shelf.picture("t/cursors/default", 24, 24, blue);
    shelf.drawing("t/cursors_scalable/text", "#ff0000", 5000);
    shelf.picture("t/cursors/text", 24, 23, blue);
    shelf.drawing("t/cursors_scalable/wait", "#ff0000");
    shelf.write("t/cursors_scalable/wait/a.svg", "no picture");
    shelf.picture("t/cursors/wait", 24, 22, blue);
    shelf.drawing("t/cursors_scalable/help", "#ff0000");
    shelf.write("t/cursors_scalable/help/metadata.json", R"([{"filename":"a.svg","nominal_size":0,"hotspot_x":1,"hotspot_y":1}])");
    shelf.picture("t/cursors/help", 24, 21, blue);
    CursorTheme theme("t", 24);
    const auto wish = theme.wish(1);
    CHECK(wish && wish->drawings.size() == 4);
    auto pictures = printed(press, *wish, longWait);
    CHECK(pictures);
    theme.take(*wish, std::move(*pictures));
    NEAR(theme.at(1, 1, 0)->buffer->width(), 32u, 0);
    NEAR(theme.at(9, 1, 0)->buffer->width(), 23u, 0);
    NEAR(theme.at(6, 1, 0)->buffer->width(), 22u, 0);
    NEAR(theme.at(3, 1, 0)->buffer->width(), 21u, 0);
    CHECK(!printed("/bin/false", *wish, shortWait));
    CHECK(!printed("/bin/echo", *wish, shortWait));
    CHECK(!printed("/nowhere/at/all", *wish, shortWait));
    CHECK(!printed("", *wish, shortWait));
}

CASE("only whole answers are read")
{
    std::vector<std::byte> bytes;
    const auto put = [&bytes](auto value) {
        const auto *raw = reinterpret_cast<const std::byte *>(&value);
        bytes.insert(bytes.end(), raw, raw + sizeof(value));
    };
    put(1u);
    put(2u);
    put(1u);
    put(1.5f);
    put(0.5f);
    put(0u);
    put(red);
    put(blue);
    const auto whole = readDrawnCursors(bytes, 1, 1);
    CHECK(whole && whole->front().front().delay == 1 && pixel(whole->front().front(), 1, 0) == blue);
    for (size_t size = 0; size < bytes.size(); ++size) {
        CHECK(!readDrawnCursors(std::span(bytes).first(size), 1, 1));
    }
    CHECK(!readDrawnCursors(bytes, 2, 1));
    CHECK(!readDrawnCursors(bytes, 0, 1));
    const float nothing = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(bytes.data() + 12, &nothing, 4);
    CHECK(!readDrawnCursors(bytes, 1, 1));
}
}

int main(int count, char **words)
{
    press = count > 1 ? words[1] : "";
    return check::run(1, words);
}
