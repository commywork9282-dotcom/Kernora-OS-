// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "edid.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"
#include "settings.h"
#include "vision.h"

#include <files.h>

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/udmabuf.h>
#include <linux/input-event-codes.h>
#include <map>
#include <random>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using namespace kengine;

namespace
{
constexpr uint32_t home = 1;
constexpr uint32_t argb = 0x34325241;
constexpr uint32_t xrgb = 0x34325258;
constexpr uint32_t xbgr = 0x34324258;
constexpr uint64_t linear = 0;
constexpr uint64_t tiled = 0x0100000000000001;
constexpr Nanoseconds interval = 1000000000000 / 60000;

struct Directory {
    Directory()
    {
        std::string pattern = (std::filesystem::temp_directory_path() / "kdp-test-XXXXXX").string();
        path = mkdtemp(pattern.data());
    }
    ~Directory()
    {
        std::filesystem::remove_all(path);
    }
    std::string path;
};

struct World {
    explicit World(const Headless::Shape &shape = {400, 300, 60000}, std::optional<float> scale = 1.0f, std::string displays = {}, const char *layout = "us", bool checked = true)
        : screen(shape, Headless::Clock::Stepped)
        , engine(loop, screen, options(scale, std::move(displays), layout, checked && shape.width * shape.height < 300000))
    {
        CHECK(engine.start());
        rest();
    }
    ~World()
    {
        CHECK(engine.oldPixels() == 0);
    }
    Engine::Options options(std::optional<float> scale, std::string displays, const char *layout, bool checked)
    {
        Engine::Options made{directory.path, {"evdev", "pc105", layout, "", ""}, scale, {0, 0, 0, 1}, [this] { return now; }};
        made.displays = std::move(displays);
        made.drawing = checked ? Engine::Drawing::Checked : Engine::Drawing::Parts;
        made.keepDisplays = [this](const std::string &text) { kept = text; };
        return made;
    }
    void settle()
    {
        for (int i = 0; i < 6; ++i) {
            loop.turn(0);
        }
    }
    void rest()
    {
        for (int i = 0; i < 10 && step(); ++i) { }
    }
    bool step()
    {
        settle();
        now += interval;
        const bool waited = screen.waiting();
        screen.show(now);
        settle();
        return waited;
    }

    Nanoseconds now = 5000000000;
    std::string kept;
    Directory directory;
    Loop loop;
    Headless screen;
    Engine engine;
};

struct Heard {
    std::string what;
    std::string text;
    uint32_t object = 0;
    uint32_t a = 0;
    uint32_t b = 0;
    float x = 0;
    float y = 0;
    uint64_t time = 0;
    uint32_t latched = 0;
};

struct TestImporter final : DmaBufImporter {
    dev_t device() const override { return makedev(226, 128); }
    std::span<const DmaFormat> formats() const override { return pairs; }
    std::unique_ptr<DmaTexture> import(const DmaBuffer &) const override
    {
        CHECK(false);
        return {};
    }
    const std::array<DmaFormat, 3> pairs{{{xrgb, 0, linear}, {xrgb, 0, tiled}, {argb, 0, linear}}};
};

struct Peer final : kdp::ConnectionEvents, kdp::BufferEvents, kdp::TransactionEvents, kdp::WindowEvents, kdp::SeatEvents, kdp::SourceEvents, kdp::ScreensEvents, kdp::DeskEvents, kdp::LockEvents, kdp::IdleEvents, kdp::CaptureEvents, kdp::StreamEvents {
    enum class Kind {
        Buffer,
        Transaction,
        Window,
        Seat,
        Source,
        Screens,
        Desk,
        Lock,
        Idle,
        Capture,
        Stream,
    };

    Peer(World &where, kdp::UniqueFd socket)
        : world(where)
        , channel(std::move(socket))
    {
    }
    static kdp::UniqueFd dial(const std::string &path)
    {
        kdp::UniqueFd socket(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
        return connect(socket.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0 ? std::move(socket) : kdp::UniqueFd();
    }
    explicit Peer(World &where)
        : Peer(where, dial(where.directory.path + "/kdp-0"))
    {
        kdp::connection::hello(channel, home, kdp::kdp_version, "test");
        talk();
    }

    void talk()
    {
        channel.flush();
        world.settle();
        open = channel.receive() && open;
        while (std::optional<kdp::Reader> message = channel.next()) {
            current = message->object();
            const auto kind = kinds.find(current);
            bool good = false;
            if (current == home) {
                good = kdp::dispatch(static_cast<kdp::ConnectionEvents &>(*this), *message);
            } else if (kind != kinds.end()) {
                switch (kind->second) {
                case Kind::Buffer:
                    good = kdp::dispatch(static_cast<kdp::BufferEvents &>(*this), *message);
                    break;
                case Kind::Transaction:
                    good = kdp::dispatch(static_cast<kdp::TransactionEvents &>(*this), *message);
                    break;
                case Kind::Window:
                    good = kdp::dispatch(static_cast<kdp::WindowEvents &>(*this), *message);
                    break;
                case Kind::Seat:
                    good = kdp::dispatch(static_cast<kdp::SeatEvents &>(*this), *message);
                    break;
                case Kind::Desk:
                    good = kdp::dispatch(static_cast<kdp::DeskEvents &>(*this), *message);
                    break;
                case Kind::Source:
                    good = kdp::dispatch(static_cast<kdp::SourceEvents &>(*this), *message);
                    break;
                case Kind::Lock:
                    good = kdp::dispatch(static_cast<kdp::LockEvents &>(*this), *message);
                    break;
                case Kind::Idle:
                    good = kdp::dispatch(static_cast<kdp::IdleEvents &>(*this), *message);
                    break;
                case Kind::Capture:
                    good = kdp::dispatch(static_cast<kdp::CaptureEvents &>(*this), *message);
                    break;
                case Kind::Stream:
                    good = kdp::dispatch(static_cast<kdp::StreamEvents &>(*this), *message);
                    break;
                case Kind::Screens:
                    good = kdp::dispatch(static_cast<kdp::ScreensEvents &>(*this), *message);
                    break;
                }
            }
            CHECK(good);
        }
    }
    void note(Heard one)
    {
        one.object = current;
        heard.push_back(std::move(one));
    }
    size_t count(const std::string &what) const
    {
        return static_cast<size_t>(std::ranges::count(heard, what, &Heard::what));
    }
    Heard last(const std::string &what) const
    {
        for (auto one = heard.rbegin(); one != heard.rend(); ++one) {
            if (one->what == what) {
                return *one;
            }
        }
        return {};
    }

    uint32_t transaction()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Transaction);
        kdp::connection::create_transaction(channel, home, id);
        return id;
    }
    uint32_t layer()
    {
        const uint32_t id = ++ids;
        kdp::connection::create_layer(channel, home, id);
        return id;
    }
    uint32_t buffer(uint32_t width, uint32_t height, uint32_t color, uint32_t format = xrgb, std::optional<uint32_t> colored = std::nullopt)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Buffer);
        kdp::connection::create_shm_buffer(channel, home, id, memory(width, height, color, F_SEAL_SHRINK, colored.value_or(width)), 0, width, height, width * 4, format);
        return id;
    }
    uint32_t buffer(kdp::UniqueFd file, uint32_t width, uint32_t height)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Buffer);
        kdp::connection::create_shm_buffer(channel, home, id, std::move(file), 0, width, height, width * 4, xrgb);
        return id;
    }
    uint32_t dmaBuffer(uint32_t width, uint32_t height, uint32_t planes, uint64_t modifier = linear, uint32_t format = xrgb)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Buffer);
        kdp::connection::create_dmabuf_buffer(channel, home, id, width, height, format, modifier, planes);
        return id;
    }
    static kdp::UniqueFd memory(uint32_t width, uint32_t height, uint32_t color, int seals, uint32_t colored = std::numeric_limits<uint32_t>::max())
    {
        kdp::UniqueFd file(memfd_create("test", MFD_CLOEXEC | MFD_ALLOW_SEALING));
        std::vector<uint32_t> pixels(size_t(width) * height, color);
        for (size_t at = 0; at < pixels.size(); ++at) {
            if (at % width >= colored) {
                pixels[at] = 0;
            }
        }
        CHECK(write(file.get(), pixels.data(), pixels.size() * 4) == static_cast<ssize_t>(pixels.size() * 4));
        if (seals) {
            fcntl(file.get(), F_ADD_SEALS, seals);
        }
        return file;
    }
    uint32_t window(uint32_t root, uint32_t kind = 1)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Window);
        kdp::connection::create_window(channel, home, id, root, kind);
        return id;
    }
    uint32_t seat()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Seat);
        kdp::connection::get_seat(channel, home, id);
        return id;
    }
    uint32_t desk()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Desk);
        kdp::connection::get_desk(channel, home, id);
        return id;
    }
    void opened(uint32_t window_id, uint32_t process, uint32_t, uint32_t flags) override
    {
        processes[window_id] = process;
        hints[window_id] = flags;
    }
    void title(uint32_t, std::string_view) override {}
    void app(uint32_t, std::string_view) override {}
    void parent(uint32_t, uint32_t) override {}
    void states(uint32_t window_id, uint32_t mask) override
    {
        note({.what = "states", .a = window_id, .b = mask});
    }
    void place(uint32_t, float, float, float, float) override {}
    void closed(uint32_t) override {}
    void stack(std::span<const std::byte>) override {}
    void desktop_shown(uint32_t) override {}
    void launching(std::string_view) override {}
    void room(uint32_t, float, float, float, float) override {}
    void outline(uint32_t, float, float, float, float) override {}
    void icon(uint32_t window_id, std::string_view name) override
    {
        note({.what = "icon", .text = std::string(name), .a = window_id});
    }
    void icon_pictures(uint32_t window_id, kdp::UniqueFd, std::span<const std::byte> sizes) override
    {
        note({.what = "icon pictures", .a = window_id, .b = static_cast<uint32_t>(sizes.size())});
    }
    void task_icon(uint32_t window_id, std::string_view name) override
    {
        note({.what = "task icon", .text = std::string(name), .a = window_id});
    }
    void task_pictures(uint32_t window_id, kdp::UniqueFd, std::span<const std::byte> sizes) override
    {
        note({.what = "task pictures", .a = window_id, .b = static_cast<uint32_t>(sizes.size())});
    }
    void task_title(uint32_t window_id, std::string_view title) override
    {
        note({.what = "task title", .text = std::string(title), .a = window_id});
    }
    void shortcut(uint32_t token, uint32_t phase) override
    {
        note({.what = "shortcut", .a = token, .b = phase});
    }
    void pressed(uint32_t button) override
    {
        note({.what = "pressed", .a = button});
    }
    void workspace_swipe(uint32_t phase, uint32_t fingers, uint32_t direction, float progress) override
    {
        note({.what = "workspace swipe", .a = phase, .b = fingers, .x = progress, .y = static_cast<float>(direction)});
    }
    void blurring(uint32_t on) override
    {
        note({.what = "blurring", .a = on});
    }
    void turned(float value, int32_t steps) override
    {
        note({.what = "turned", .a = static_cast<uint32_t>(value), .b = static_cast<uint32_t>(steps)});
    }
    void picked(uint32_t window_id, float x, float y) override
    {
        note({.what = "picked", .a = window_id, .x = x, .y = y});
    }
    void menu_wanted(uint32_t window_id, float x, float y) override
    {
        note({.what = "menu_wanted", .a = window_id, .x = x, .y = y});
    }
    void pointed(float x, float y) override
    {
        note({.what = "pointed", .x = x, .y = y});
    }
    void desktop_info(std::string_view, std::string_view) override {}
    void desktops_done(uint32_t, std::string_view) override {}
    void current_desktop(std::string_view) override {}
    void window_desktops(uint32_t, std::string_view) override {}
    void desktop_action(uint32_t, uint32_t, std::string_view, uint32_t, std::string_view) override {}
    void opacity(uint32_t window_id, float value) override
    {
        note({.what = "opacity", .a = window_id, .x = value});
    }
    void screen_edge(uint32_t, uint32_t) override {}
    void tile(uint32_t window_id, uint32_t tile) override
    {
        note({.what = "tile", .a = window_id, .b = tile});
    }
    void tile_pulled(uint32_t tile, uint32_t edges, float x, float y) override
    {
        note({.what = "tile pulled", .a = tile, .b = edges, .x = x, .y = y});
    }
    void active_screen(uint32_t output) override
    {
        note({.what = "active screen", .a = output});
    }
    void pointer_at(float x, float y) override
    {
        note({.what = "pointer at", .x = x, .y = y});
    }
    void rung(uint32_t window_id) override
    {
        note({.what = "rung", .a = window_id});
    }
    void class_of(uint32_t window_id, std::string_view name, std::string_view class_name, std::string_view role, std::string_view machine) override
    {
        note({.what = "class", .text = std::string(name) + '|' + std::string(class_name) + '|' + std::string(role) + '|' + std::string(machine), .a = window_id});
    }
    void rule_changed(std::string_view rule, std::string_view key, std::string_view value) override
    {
        note({.what = "rule", .text = std::string(rule) + '|' + std::string(key) + '|' + std::string(value)});
    }
    void window_keys(uint32_t window_id, std::string_view text, uint32_t fixed) override
    {
        note({.what = "keys", .text = std::string(text), .a = window_id, .b = fixed});
    }
    void colours(uint32_t window_id, std::string_view scheme) override
    {
        note({.what = "colours", .text = std::string(scheme), .a = window_id});
    }

    uint32_t source(const std::vector<std::string> &types)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Source);
        kdp::connection::create_source(channel, home, id);
        for (const std::string &type : types) {
            kdp::source::add_type(channel, id, type);
        }
        return id;
    }
    uint32_t screens()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Screens);
        kdp::connection::get_screens(channel, home, id);
        return id;
    }
    void colored(uint32_t change, uint32_t layer_id, float width, float height, Color color)
    {
        kdp::transaction::set_size(channel, change, layer_id, width, height);
        kdp::transaction::set_color(channel, change, layer_id, color.red, color.green, color.blue, color.alpha);
    }
    void answer(uint32_t window_id)
    {
        kdp::window::ack_configure(channel, window_id, last("configure").a);
    }

    void welcome(uint32_t version, uint32_t roles, uint32_t) override
    {
        note({.what = "welcome", .a = version, .b = roles});
    }
    void done(uint32_t serial) override
    {
        note({.what = "done", .a = serial});
    }
    void error(uint32_t object, uint32_t code, std::string_view why) override
    {
        reason = why;
        note({.what = "error", .a = code, .b = object});
    }
    void deleted(uint32_t id) override
    {
        note({.what = "deleted", .a = id});
    }
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t) override
    {
        monitors[name] = std::string(connector) + '|' + std::string(maker) + '|' + std::string(model) + '|' + std::to_string(wide) + 'x' + std::to_string(high);
    }
    void output(uint32_t name, float, float, float width, float height, float, uint32_t) override
    {
        note({.what = "output", .a = name, .x = width, .y = height});
    }
    void output_gone(uint32_t name) override
    {
        note({.what = "output gone", .a = name});
    }
    void output_turn(uint32_t name, uint32_t turn) override
    {
        outputTurns[name] = turn;
    }
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t on) override
    {
        note({.what = "touching", .a = on});
    }
    void monitor_code(uint32_t name, std::string_view code) override
    {
        codes[name] = code;
    }
    void overheard_key(uint32_t, uint64_t time, uint32_t key, uint32_t pressed) override
    {
        note({.what = pressed ? "hears down" : "hears up", .a = key, .time = time});
    }
    void overheard_modifiers(uint32_t, uint32_t depressed, uint32_t, uint32_t locked, uint32_t) override
    {
        note({.what = "hears modifiers", .a = depressed, .b = locked});
    }
    void overheard_button(uint32_t, uint64_t, uint32_t button, uint32_t pressed) override
    {
        note({.what = pressed ? "hears press" : "hears release", .a = button});
    }
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t entries) override
    {
        note({.what = "dmabuf", .a = entries, .time = device});
        struct stat info {};
        constexpr int seals = F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_WRITE | F_SEAL_SEAL;
        const int actualSeals = fcntl(table.get(), F_GET_SEALS);
        CHECK(table && actualSeals >= 0 && (actualSeals & seals) == seals);
        CHECK(fstat(table.get(), &info) == 0 && info.st_size == entries * 16);
        CHECK(entries > 0 && entries <= 4096);
        if (entries > 0 && entries <= 4096) {
            dmaFormats.resize(entries);
            CHECK(read(table.get(), dmaFormats.data(), entries * 16) == static_cast<ssize_t>(entries * 16));
            CHECK(std::ranges::all_of(dmaFormats, [](const DmaFormat &pair) { return pair.padding == 0; }));
        }
    }
    std::vector<DmaFormat> dmaFormats;
    void failed() override
    {
        note({.what = "failed"});
    }
    void bounds(float, float) override
    {
    }
    void place(float, float) override {}
    void number(uint32_t) override {}
    void borders(float left, float top, float right, float bottom) override
    {
        note({.what = "borders", .x = left + right, .y = top + bottom});
    }
    void placed(float x, float y) override
    {
        note({.what = "placed", .x = x, .y = y});
    }
    void screen(uint32_t name, std::string_view connector, std::string_view, std::string_view, std::span<const std::byte> edid, uint32_t, uint32_t, uint32_t) override
    {
        note({.what = "screen", .a = name, .b = static_cast<uint32_t>(edid.size())});
        connectors[name] = connector;
    }
    void mode(uint32_t, uint32_t mode, uint32_t width, uint32_t height, uint32_t refresh, uint32_t) override
    {
        note({.what = "mode", .a = mode, .x = static_cast<float>(width), .y = static_cast<float>(height), .time = refresh});
    }
    void state(uint32_t name, uint32_t enabled, uint32_t mode, int32_t x, int32_t y, float scale, uint32_t, float brightness, uint32_t soft) override
    {
        note({.what = "state", .a = name, .b = mode, .x = scale, .y = brightness, .time = enabled * 2 + soft});
        spot = {static_cast<float>(x), static_cast<float>(y)};
    }
    void gone(uint32_t name) override
    {
        note({.what = "gone", .a = name});
    }
    void done() override
    {
        note({.what = "all"});
    }
    void light(uint32_t name, float level) override
    {
        note({.what = "light", .a = name, .x = level});
    }
    void turned(uint32_t screen, uint32_t turn) override
    {
        note({.what = "turned", .a = screen, .b = turn});
    }
    void power(uint32_t screen, uint32_t mode, uint32_t supported) override
    {
        note({.what = "power", .a = screen, .b = mode, .time = supported});
    }
    void state(uint32_t value) override { note({.what = "lock", .a = value}); }
    void idled() override { note({.what = "idle"}); }
    void resumed() override { note({.what = "resume"}); }
    void changed(uint32_t) override {}
    void done(uint32_t number, uint64_t) override { note({.what = "captured", .a = number}); }
    void failed(uint32_t number) override { note({.what = "capture failed", .a = number}); }

    uint32_t lock()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Lock);
        kdp::connection::get_lock(channel, home, id);
        talk();
        return id;
    }
    uint32_t idle()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Idle);
        kdp::connection::get_idle(channel, home, id);
        return id;
    }
    uint32_t capture()
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Capture);
        kdp::connection::get_capture(channel, home, id);
        return id;
    }
    uint32_t stream(uint32_t camera, uint32_t kind, uint32_t window, Rect area, float scale = 1, uint32_t options = 0)
    {
        const uint32_t id = ++ids;
        kinds.emplace(id, Kind::Stream);
        kdp::capture::stream(channel, camera, id, kind, window, area.x, area.y, area.width, area.height, scale, options);
        return id;
    }
    void plane(kdp::UniqueFd memory, uint32_t, uint32_t stride) override
    {
        CHECK(stride > 0);
        given = std::move(memory);
        givenStride = stride;
    }
    void buffer(uint32_t index, uint32_t width, uint32_t height, uint32_t format, uint64_t, uint32_t shared) override
    {
        CHECK(format == argb && !shared && givenStride == width * 4);
        pictures[index] = {std::move(given), width, height};
        note({.what = "picture", .a = index, .x = static_cast<float>(width), .y = static_cast<float>(height)});
    }
    void forget(uint32_t index) override
    {
        pictures.erase(index);
        note({.what = "forget", .a = index});
    }
    void frame(uint32_t index, uint64_t time, float x, float y, float width, float height, float windowWidth, float windowHeight) override
    {
        note({.what = "frame", .a = index, .x = windowWidth, .y = windowHeight, .time = time});
        around = {x, y, width, height};
    }
    void ended() override
    {
        note({.what = "ended"});
    }
    std::array<int, 4> seen(uint32_t index, uint32_t x, uint32_t y)
    {
        const Picture &picture = pictures.at(index);
        std::array<uint8_t, 4> pixel{};
        CHECK(pread(picture.memory.get(), pixel.data(), 4, off_t{4} * (y * picture.width + x)) == 4);
        return {pixel[2], pixel[1], pixel[0], pixel[3]};
    }
    struct Picture {
        kdp::UniqueFd memory;
        uint32_t width;
        uint32_t height;
    };
    std::map<uint32_t, Picture> pictures;
    kdp::UniqueFd given;
    uint32_t givenStride = 0;
    Rect around;

    void applied(uint32_t serial, uint32_t good) override
    {
        note({.what = "applied", .a = serial, .b = good});
    }
    std::map<uint32_t, std::string> connectors;
    Point spot;
    void selection(uint32_t kind, uint32_t number, std::string_view types) override
    {
        note({.what = "selection", .a = kind, .b = number});
        offered = types;
    }
    void send(std::string_view type, kdp::UniqueFd to) override
    {
        note({.what = "send " + std::string(type)});
        CHECK(write(to.get(), "hello", 5) == 5);
    }
    void cancelled() override
    {
        note({.what = "cancelled"});
    }
    void released() override
    {
        note({.what = "released"});
    }
    void presented(uint32_t serial, uint64_t time, uint32_t) override
    {
        note({.what = "presented", .a = serial, .time = time});
    }
    void drawn(uint32_t serial, uint64_t time) override
    {
        note({.what = "drawn", .a = serial, .time = time});
    }
    void unused(uint32_t number) override
    {
        note({.what = "unused", .a = number});
    }
    void finished(uint32_t layer_id, uint32_t property, float value) override
    {
        note({.what = "finished", .a = layer_id, .b = property, .x = value});
    }
    void configure(uint32_t serial, float width, float height, uint32_t states, float) override
    {
        note({.what = "configure", .a = serial, .b = states, .x = width, .y = height});
    }
    void screens(uint32_t own, uint32_t main, std::span<const std::byte> all) override
    {
        note({.what = "screens", .a = own, .b = main, .x = static_cast<float>(all.size() / sizeof(uint32_t))});
    }
    void close() override
    {
        note({.what = "close"});
    }
    void kill() override
    {
        note({.what = "kill"});
    }
    void capabilities(uint32_t mask) override
    {
        note({.what = "capabilities", .a = mask});
    }
    void keymap(uint32_t format, kdp::UniqueFd file, uint32_t size) override
    {
        note({.what = "keymap", .a = format, .b = size});
        keys = std::move(file);
    }
    void repeat(uint32_t delay, uint32_t between) override
    {
        note({.what = "repeat", .a = delay, .b = between});
    }
    void pointer_enter(uint32_t serial, uint32_t layer_id, float x, float y) override
    {
        note({.what = "enter", .a = serial, .b = layer_id, .x = x, .y = y});
    }
    void pointer_leave(uint32_t serial, uint32_t layer_id) override
    {
        note({.what = "leave", .a = serial, .b = layer_id});
    }
    void pointer_axis_inverted(uint64_t, uint32_t, float, int32_t, uint32_t) override {}
    void pointer_gesture(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float) override {}
    void tablet_device(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string_view, std::string_view, std::span<const std::byte>) override {}
    void tablet_removed(uint32_t) override {}
    void virtual_keyboard_state(uint32_t mask) override
    {
        note({.what = "keyboard state", .a = mask});
    }
    void keyboard_protected(uint32_t) override {}
    void tablet_tool(uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t) override {}
    void tablet_input(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float, float, uint32_t,
                      uint32_t, uint32_t, uint32_t, float) override {}
    void layouts(uint32_t group, std::string_view names) override
    {
        note({.what = "layouts", .a = group});
        layoutNames = names;
    }
    void relative_motion(uint64_t, float, float, float, float) override {}
    void pointer_constraint(uint32_t, uint32_t) override {}
    void pointer_motion(uint64_t time, float x, float y) override
    {
        note({.what = "motion", .x = x, .y = y, .time = time});
    }
    void pointer_button(uint32_t serial, uint64_t, uint32_t, uint32_t pressed) override
    {
        note({.what = pressed ? "press" : "release", .a = serial});
    }
    void pointer_axis(uint64_t, uint32_t, float value, int32_t, uint32_t) override
    {
        note({.what = "axis", .x = value});
    }
    void keyboard_enter(uint32_t serial, uint32_t window_id, std::span<const std::byte>) override
    {
        note({.what = "focus", .a = serial, .b = window_id});
    }
    void keyboard_leave(uint32_t serial, uint32_t window_id) override
    {
        note({.what = "blur", .a = serial, .b = window_id});
    }
    void key(uint32_t, uint64_t, uint32_t code, uint32_t pressed) override
    {
        note({.what = pressed ? "key down" : "key up", .a = code});
    }
    void modifiers(uint32_t, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) override
    {
        note({.what = "modifiers", .a = depressed, .b = locked, .time = group, .latched = latched});
    }
    void touch_down(uint32_t serial, uint64_t, uint32_t layer_id, int32_t, float x, float y) override
    {
        note({.what = "touch", .a = serial, .b = layer_id, .x = x, .y = y});
    }
    void touch_motion(uint64_t, int32_t, float x, float y) override
    {
        note({.what = "slide", .x = x, .y = y});
    }
    void touch_up(uint32_t serial, uint64_t, int32_t) override
    {
        note({.what = "lift", .a = serial});
    }
    void touch_cancel() override
    {
        note({.what = "cancel"});
    }

    World &world;
    kdp::Channel channel;
    std::map<uint32_t, Kind> kinds;
    std::vector<Heard> heard;
    kdp::UniqueFd keys;
    std::string reason;
    std::string offered;
    std::string layoutNames;
    std::map<uint32_t, std::string> monitors;
    std::map<uint32_t, std::string> codes;
    std::map<uint32_t, uint32_t> outputTurns;
    std::map<uint32_t, uint32_t> hints;
    std::map<uint32_t, uint32_t> processes;
    uint32_t ids = 1;
    uint32_t current = 0;
    bool open = true;
};

struct Shown {
    explicit Shown(World &world, float width = 200, float height = 100, Color color = {1, 0, 0, 1})
        : peer(world)
        , root(peer.layer())
        , window(peer.window(root))
        , change(peer.transaction())
    {
        peer.talk();
        peer.answer(window);
        peer.colored(change, root, width, height, color);
        kdp::transaction::commit(peer.channel, change, 1);
        peer.talk();
        world.step();
        peer.talk();
    }
    Peer peer;
    uint32_t root;
    uint32_t window;
    uint32_t change;
};

bool is(World &world, int x, int y, std::array<int, 3> wanted, int allowed = 1)
{
    const std::array<uint8_t, 4> pixel = world.screen.pixel(x, y);
    const bool same = std::abs(pixel[0] - wanted[0]) <= allowed && std::abs(pixel[1] - wanted[1]) <= allowed && std::abs(pixel[2] - wanted[2]) <= allowed;
    if (!same) {
        std::cerr << x << ',' << y << " is " << int(pixel[0]) << ' ' << int(pixel[1]) << ' ' << int(pixel[2]) << '\n';
    }
    return same;
}
}

CASE("a monitor is called by its connector, and its scale follows its size and the stored settings")
{
    const Monitor monitor{"DP-3", "Red Hat, Inc.", "Panel 7", "RHT 1 2 3 4 5", "aa", "", 600, 340, false};
    const std::string displays = R"([{"name":"outputs","data":[{"connectorName":"DP-3","edidIdentifier":"RHT 1 2 3 4 5","edidHash":"aa","scale":1.25}]},
        {"name":"setups","data":[{"lidClosed":false,"outputs":[{"enabled":true,"outputIndex":0,"position":{"x":50,"y":20},"priority":0}]}]}])";
    for (const bool known : {false, true}) {
        World world({3000, 1700, 60000, monitor}, std::nullopt, known ? displays : std::string{});
        Peer peer(world);
        CHECK(std::abs(peer.last("output").x - 3000 / (known ? 1.25f : 1.3f)) < 0.01f);
        CHECK(world.engine.desktop().screens().at(peer.last("output").a).area.width == (known ? 2400 : 2308));
        const uint32_t name = peer.last("output").a;
        CHECK(peer.monitors[name] == "DP-3|Red Hat, Inc.|Panel 7|600x340");
        CHECK(world.engine.desktop().screens().at(name).area.x == (known ? 50 : 0));
        CHECK(world.engine.desktop().screens().at(name).area.y == (known ? 20 : 0));
    }
}

CASE("a client is greeted, told about the screen and answered")
{
    World world({400, 300, 60000}, 2.0f);
    CHECK(world.engine.server().display() == "kdp-0");
    Peer peer(world);
    CHECK(peer.heard.size() == 2 + peer.count("dmabuf"));
    CHECK(peer.count("dmabuf") <= 1);
    CHECK(peer.heard.front().what == "welcome");
    CHECK(peer.heard.back().what == "output");
    CHECK(peer.last("welcome").a == 1 && peer.last("welcome").b == 0);
    CHECK(peer.last("output").x == 200 && peer.last("output").y == 150);
    kdp::connection::sync(peer.channel, home, 77);
    peer.talk();
    CHECK(peer.last("done").a == 77);

    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    world.engine.server().adopt(kdp::UniqueFd(pair[0]), 5);
    Peer trusted(world, kdp::UniqueFd(pair[1]));
    kdp::connection::hello(trusted.channel, home, 1, "shell");
    trusted.talk();
    CHECK(trusted.last("welcome").b == 5);

    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    kdp::connection::open_connection(trusted.channel, home, kdp::UniqueFd(pair[0]), 1, 0);
    trusted.talk();
    Peer second(world, kdp::UniqueFd(pair[1]));
    kdp::connection::hello(second.channel, home, 1, "opened by the shell");
    second.talk();
    CHECK(trusted.open && second.last("welcome").b == 1);
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    kdp::connection::open_connection(second.channel, home, kdp::UniqueFd(pair[0]), 4, 0);
    second.talk();
    CHECK(second.last("error").a == 6);
    const kdp::UniqueFd unused(pair[1]);
}

CASE("dma-buf feedback follows welcome and malformed planes are rejected")
{
    World world;
    const SeatInfo seat;
    TestImporter importer;
    Server server(world.loop, world.engine.desktop(), seat);
    server.offerDmabufs(importer);

    const auto test = [&](auto scenario) {
        int sockets[2] = {-1, -1};
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sockets) == 0);
        CHECK(server.adopt(kdp::UniqueFd(sockets[0]), 0));
        Peer peer(world, kdp::UniqueFd(sockets[1]));
        kdp::connection::hello(peer.channel, home, kdp::kdp_version, "dma-buf");
        peer.talk();
        CHECK(peer.heard.size() == 3);
        if (peer.heard.size() != 3) {
            return;
        }
        CHECK(peer.heard[0].what == "welcome" && peer.heard[1].what == "dmabuf" && peer.heard[2].what == "output");
        CHECK(peer.heard[1].time == importer.device() && peer.dmaFormats.size() == importer.pairs.size());
        CHECK(std::ranges::equal(peer.dmaFormats, importer.pairs, [](const DmaFormat &a, const DmaFormat &b) {
            return a.format == b.format && a.modifier == b.modifier;
        }));
        scenario(peer);
    };
    const auto error = [](Peer &peer, uint32_t buffer, uint32_t code) {
        peer.talk();
        const Heard event = peer.last("error");
        if (peer.open || event.a != code || event.b != buffer) {
            std::cerr << "expected disconnect for buffer " << buffer << " with error " << code
                      << ", got buffer " << event.b << " and error " << event.a << ": " << peer.reason << std::endl;
            CHECK(false);
        }
    };
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(0, 4, 1), 5); });
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(4, 16385, 1), 5); });
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(4, 4, 0), 5); });
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(4, 4, 2), 5); });
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(4, 4, 5, tiled), 7); });
    test([&](Peer &peer) { error(peer, peer.dmaBuffer(4, 4, 1, linear, xbgr), 5); });
    test([&](Peer &peer) {
        const auto buffer = peer.dmaBuffer(4, 4, 1);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 12);
        error(peer, buffer, 5);
    });
    test([&](Peer &peer) {
        const auto buffer = peer.dmaBuffer(4, 4, 1, tiled);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), UINT32_MAX, 16);
        error(peer, buffer, 5);
    });
    test([&](Peer &peer) {
        const auto buffer = peer.buffer(4, 4, 0);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        error(peer, buffer, 8);
    });
    test([&](Peer &peer) {
        const auto buffer = peer.dmaBuffer(4, 4, 2, tiled);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        peer.talk();
        CHECK(peer.open && peer.count("failed") == 0);
        const auto tx = peer.transaction();
        const auto layer = peer.layer();
        kdp::transaction::set_buffer(peer.channel, tx, layer, buffer, 1);
        error(peer, buffer, 8);
    });
    test([&](Peer &peer) {
        const auto buffer = peer.dmaBuffer(4, 4, 4, tiled);
        for (int plane = 0; plane < 3; ++plane) {
            kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        }
        peer.talk();
        CHECK(peer.open && peer.count("failed") == 0);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        kdp::connection::sync(peer.channel, home, 97);
        peer.talk();
        CHECK(peer.open && peer.count("failed") == 1 && peer.last("failed").object == buffer && peer.last("done").a == 97);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        error(peer, buffer, 8);
    });
    test([](Peer &peer) {
        const auto buffer = peer.dmaBuffer(4, 4, 1);
        kdp::buffer::plane(peer.channel, buffer, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 16);
        peer.talk();
        CHECK(peer.open && peer.last("failed").object == buffer);
        kdp::buffer::destroy(peer.channel, buffer);
        peer.talk();
        CHECK(peer.open && peer.last("deleted").a == buffer);
    });
    test([&](Peer &peer) {
        for (unsigned i = 0; i < 1023; ++i) {
            peer.dmaBuffer(4, 4, 1);
            if (i % 64 == 63) {
                peer.talk();
            }
        }
        peer.buffer(4, 4, 0);
        kdp::connection::sync(peer.channel, home, 123);
        peer.talk();
        CHECK(peer.open && peer.count("error") == 0 && peer.last("done").a == 123);
        error(peer, peer.dmaBuffer(4, 4, 1), 7);
    });
}

CASE("headless feedback describes the EGL device and a real dma-buf is sampled and released")
{
    World world;
    Peer peer(world);
    DmaBufGraphics graphics(world.screen.gpu());
    CHECK(peer.count("dmabuf") == (graphics.device() && !graphics.formats().empty() ? 1u : 0u));
    if (peer.count("dmabuf")) {
        CHECK(peer.last("dmabuf").time == graphics.device());
        CHECK(std::ranges::equal(peer.dmaFormats, graphics.formats(), [](const DmaFormat &a, const DmaFormat &b) {
            return a.format == b.format && a.modifier == b.modifier;
        }));
    }

    kdp::UniqueFd udma(open("/dev/udmabuf", O_RDWR | O_CLOEXEC));
    const bool node = std::filesystem::is_directory("/dev/dri") && world.screen.gpu().renderDevice();
    if (!udma || !node) {
        std::cerr << "skip real dma-buf sampling and release:"
                  << (!udma ? " /dev/udmabuf unavailable" : "")
                  << (!node ? " EGL render node unavailable" : "") << '\n';
        return;
    }
    if (!std::ranges::any_of(peer.dmaFormats, [](const DmaFormat &pair) { return pair.format == xrgb && pair.modifier == linear; })) {
        std::cerr << "skip real dma-buf sampling and release: EGL has no linear XRGB8888 for GL_TEXTURE_2D\n";
        return;
    }

    constexpr uint32_t size = 128;
    const uint32_t bytes = size * size * 4;
    auto backing = Peer::memory(size, size, 0x00ff0000, F_SEAL_SHRINK);
    udmabuf_create create{static_cast<uint32_t>(backing.get()), UDMABUF_FLAGS_CLOEXEC, 0, bytes};
    kdp::UniqueFd dma(ioctl(udma.get(), UDMABUF_CREATE, &create));
    CHECK(dma);
    if (!dma) {
        return;
    }
    const auto buffer = peer.dmaBuffer(size, size, 1);
    kdp::buffer::plane(peer.channel, buffer, std::move(dma), 0, size * 4);
    const auto root = peer.layer();
    const auto window = peer.window(root);
    const auto tx = peer.transaction();
    peer.talk();
    CHECK(peer.count("failed") == 0);
    if (peer.count("failed")) {
        return;
    }
    peer.answer(window);
    kdp::transaction::set_buffer(peer.channel, tx, root, buffer, 1);
    kdp::transaction::commit(peer.channel, tx, 1);
    peer.talk();
    CHECK(world.step());
    peer.talk();
    CHECK(is(world, 200, 150, {255, 0, 0}));
    CHECK(peer.count("released") == 0);

    const auto replacement = peer.buffer(size, size, 0x000000ff);
    kdp::transaction::set_buffer(peer.channel, tx, root, replacement, 1);
    kdp::transaction::commit(peer.channel, tx, 2);
    peer.talk();
    if (!world.screen.gpu().hasNativeFence()) {
        CHECK(peer.count("released") == 0);
    }
    for (int i = 0; i < 20 && peer.count("released") == 0; ++i) {
        world.loop.turn(2000000);
        world.step();
        peer.talk();
    }
    CHECK(is(world, 200, 150, {0, 0, 255}));
    CHECK(peer.count("released") == 1 && peer.last("released").object == buffer);
}

CASE("the socket is private, is not shared and goes away")
{
    Directory directory;
    const std::string path = directory.path + "/kdp-0";
    Loop loop;
    Desktop desktop([] { }, [] { return Nanoseconds{0}; });
    const SeatInfo seat;
    {
        Server one(loop, desktop, seat);
        Server two(loop, desktop, seat);
        CHECK(one.listen(directory.path) && two.listen(directory.path));
        CHECK(one.display() == "kdp-0" && two.display() == "kdp-1");
        CHECK((std::filesystem::status(path).permissions() & std::filesystem::perms::all) == (std::filesystem::perms::owner_read | std::filesystem::perms::owner_write));
    }
    CHECK(!std::filesystem::exists(path));
    std::ofstream(path) << "left by a crash";
    Server again(loop, desktop, seat);
    CHECK(again.listen(directory.path) && again.display() == "kdp-0");
}

CASE("a picture reaches the screen and the buffer comes back")
{
    World world;
    Peer peer(world);
    const uint32_t root = peer.layer();
    const uint32_t window = peer.window(root);
    const uint32_t change = peer.transaction();
    const uint32_t red = peer.buffer(200, 100, 0xffff0000);
    const uint32_t blue = peer.buffer(200, 100, 0xff0000ff);
    peer.talk();
    CHECK(peer.last("configure").x == 0);
    peer.answer(window);
    kdp::transaction::set_buffer(peer.channel, change, root, red, 1);
    kdp::transaction::commit(peer.channel, change, 10);
    peer.talk();
    peer.talk();
    CHECK(world.screen.waiting());
    CHECK(peer.count("presented") == 0);
    CHECK(peer.count("drawn") == 1 && peer.last("drawn").a == 10 && peer.last("drawn").object == change);
    CHECK(world.step());
    peer.talk();
    CHECK(peer.count("drawn") == 1);
    CHECK(peer.last("drawn").time == peer.last("presented").time);
    CHECK(peer.last("presented").a == 10 && peer.last("presented").object == change);
    CHECK(peer.last("presented").time == static_cast<uint64_t>(world.now));
    CHECK(is(world, 110, 105, {255, 0, 0}));
    CHECK(is(world, 90, 105, {0, 0, 0}));
    CHECK(is(world, 110, 95, {0, 0, 0}));
    CHECK(is(world, 295, 195, {255, 0, 0}));
    CHECK(peer.count("released") == 0);

    kdp::transaction::set_buffer(peer.channel, change, root, blue, 1);
    kdp::transaction::commit(peer.channel, change, 11);
    peer.talk();
    world.step();
    peer.talk();
    CHECK(is(world, 110, 105, {0, 0, 255}));
    CHECK(peer.count("released") == 1 && peer.last("released").object == red);

    kdp::transaction::set_buffer(peer.channel, change, root, blue, 1);
    kdp::transaction::commit(peer.channel, change, 12);
    peer.talk();
    CHECK(peer.count("released") == 1);
    kdp::buffer::destroy(peer.channel, blue);
    peer.talk();
    CHECK(peer.last("deleted").a == blue);
    world.step();
    world.step();
    CHECK(is(world, 110, 105, {0, 0, 255}));
    CHECK(peer.open);
}

CASE("a crop shows only a part of the buffer and gives the layer its size")
{
    World world;
    Peer peer(world);
    const uint32_t root = peer.layer();
    const uint32_t window = peer.window(root);
    const uint32_t change = peer.transaction();
    const uint32_t id = ++peer.ids;
    kdp::UniqueFd file(memfd_create("test", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    std::vector<uint32_t> pixels(100 * 100, 0xffff0000);
    for (uint32_t y = 20; y < 60; ++y) {
        for (uint32_t x = 30; x < 80; ++x) {
            pixels[y * 100 + x] = 0xff00ff00;
        }
    }
    CHECK(write(file.get(), pixels.data(), pixels.size() * 4) == 40000);
    fcntl(file.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    peer.kinds.emplace(id, Peer::Kind::Buffer);
    kdp::connection::create_shm_buffer(peer.channel, home, id, std::move(file), 0, 100, 100, 400, xrgb);
    peer.talk();
    peer.answer(window);
    kdp::transaction::set_buffer(peer.channel, change, root, id, 0.5f);
    kdp::transaction::set_crop(peer.channel, change, root, 30, 20, 50, 40);
    kdp::transaction::commit(peer.channel, change, 1);
    peer.talk();
    world.rest();
    CHECK(is(world, 151, 111, {0, 255, 0}));
    CHECK(is(world, 248, 188, {0, 255, 0}));
    CHECK(is(world, 148, 150, {0, 0, 0}));
    CHECK(is(world, 252, 150, {0, 0, 0}));
    kdp::transaction::set_crop(peer.channel, change, root, 0, 0, 0, 0);
    kdp::transaction::commit(peer.channel, change, 2);
    peer.talk();
    world.rest();
    CHECK(is(world, 155, 115, {255, 0, 0}));
}

CASE("frames are drawn while something moves and stop when it rests")
{
    World world;
    Shown shown(world);
    Peer &peer = shown.peer;
    const uint32_t dot = peer.layer();
    peer.colored(shown.change, dot, 20, 20, {0, 1, 0, 1});
    kdp::transaction::set_parent(peer.channel, shown.change, dot, shown.root);
    kdp::transaction::commit(peer.channel, shown.change, 2);
    peer.talk();
    world.step();
    CHECK(is(world, 105, 105, {0, 255, 0}));
    world.step();
    CHECK(!world.step());
    world.now += 7000000000;

    kdp::transaction::animate_curve(peer.channel, shown.change, dot, 1, 100, 100000, 0, 0, 1, 1, 0);
    kdp::transaction::commit(peer.channel, shown.change, 3);
    peer.talk();
    world.step();
    CHECK(is(world, 105, 105, {0, 255, 0}));
    CHECK(is(world, 125, 105, {255, 0, 0}));
    world.step();
    world.step();
    world.step();
    CHECK(is(world, 105, 105, {255, 0, 0}));
    CHECK(is(world, 160, 105, {0, 255, 0}));
    int frames = 0;
    while (world.step() && frames < 60) {
        ++frames;
    }
    peer.talk();
    CHECK(frames >= 2 && frames <= 6);
    CHECK(is(world, 205, 105, {0, 255, 0}));
    CHECK(peer.count("finished") == 1);
    CHECK(peer.last("finished").a == dot && peer.last("finished").b == 1 && peer.last("finished").x == 100);

    kdp::transaction::animate_spring(peer.channel, shown.change, dot, 1, 0, 800, 1, 0, 0, 0);
    kdp::transaction::commit(peer.channel, shown.change, 4);
    peer.talk();
    frames = 0;
    while (world.step() && frames < 200) {
        ++frames;
    }
    peer.talk();
    CHECK(frames > 10 && frames < 60);
    CHECK(peer.count("finished") == 2);
    CHECK(is(world, 105, 105, {0, 255, 0}));
}

CASE("input reaches the client with a keymap it can trust")
{
    World world;
    Shown shown(world);
    Peer &peer = shown.peer;
    const uint32_t seat = peer.seat();
    peer.talk();
    CHECK(peer.last("capabilities").a == 3 && peer.last("capabilities").object == seat);
    CHECK(peer.last("keymap").a == 1 && peer.last("keymap").b > 1000);
    CHECK(fcntl(peer.keys.get(), F_GET_SEALS) == (F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL));
    CHECK(peer.last("focus").b == shown.window);
    CHECK(peer.last("enter").b == shown.root);

    BackendEvents &input = world.screen.input();
    input.pointerPlaced(world.now, 0.3f, 0.4f);
    peer.talk();
    NEAR(peer.last("motion").x, 20, 0.01);
    NEAR(peer.last("motion").y, 20, 0.01);
    input.pointerButton(world.now, 0x110, true);
    input.keyChanged(world.now, 42, true);
    input.keyChanged(world.now, 30, true);
    input.pointerAxis(world.now, false, 15, 120, AxisSource::Wheel);
    peer.talk();
    CHECK(peer.count("press") == 1 && peer.count("axis") == 1);
    CHECK(peer.count("key down") == 2 && peer.last("modifiers").a == 1);
    kdp::window::begin_move(peer.channel, shown.window, peer.last("press").a);
    peer.talk();
    CHECK(peer.count("leave") == 1);
    input.pointerMoved(world.now, 50, 20);
    world.rest();
    CHECK(is(world, 155, 125, {255, 0, 0}));
    CHECK(is(world, 145, 125, {0, 0, 0}));
    CHECK(is(world, 345, 215, {255, 0, 0}));
    input.pointerButton(world.now, 0x110, false);
    peer.talk();
    CHECK(peer.count("enter") == 2);
    input.touchDown(world.now, 0, 0.5f, 0.5f);
    peer.talk();
    CHECK(peer.last("capabilities").a == 7);
    CHECK(peer.last("touch").x == 50 && peer.last("touch").y == 30);
}

CASE("the seat has what is plugged in")
{
    World world;
    Shown shown(world);
    Peer &peer = shown.peer;
    peer.seat();
    peer.talk();
    CHECK(peer.last("capabilities").a == (HasPointer | HasKeyboard));
    auto &devices = static_cast<InputDeviceObserver &>(world.engine);
    const auto has = [&](uint32_t capabilities, size_t told) {
        peer.talk();
        return peer.last("capabilities").a == capabilities && peer.count("capabilities") == told;
    };
    devices.deviceAdded({.sysname = "event1", .name = "Mouse", .capabilities = DevicePointer});
    CHECK(has(HasPointer | HasKeyboard, 1));
    devices.deviceAdded({.sysname = "event2", .name = "Screen", .capabilities = DeviceTouch});
    CHECK(has(HasPointer | HasKeyboard | HasTouch, 2));
    devices.deviceAdded({.sysname = "event3", .name = "Touchpad", .capabilities = DevicePointer});
    devices.deviceRemoved("event1");
    CHECK(has(HasPointer | HasKeyboard | HasTouch, 2));
    devices.deviceRemoved("event3");
    CHECK(has(HasKeyboard | HasTouch, 3));
    devices.deviceRemoved("event2");
    CHECK(has(HasKeyboard, 4));
    devices.deviceAdded({.sysname = "event1", .name = "Mouse", .capabilities = DevicePointer});
    CHECK(has(HasPointer | HasKeyboard, 5));
}

CASE("a mistake ends only the client that made it")
{
    World world;
    Shown good(world);
    struct Mistake {
        const char *name;
        uint32_t code;
        std::function<void(Peer &)> make;
    };
    const float bad = 1e30f;
    const std::vector<Mistake> mistakes = {
        {"an id twice", 4, [](Peer &p) { kdp::connection::create_layer(p.channel, home, p.layer()); }},
        {"the id of the connection", 4, [](Peer &p) { kdp::connection::create_layer(p.channel, home, 1); }},
        {"a huge id", 4, [](Peer &p) { kdp::connection::create_layer(p.channel, home, 0x80000000); }},
        {"no such object", 2, [](Peer &p) { kdp::layer::destroy(p.channel, 99); }},
        {"a layer of nobody", 2, [](Peer &p) { kdp::transaction::set_order(p.channel, p.transaction(), 99, 1); }},
        {"a wrong request", 1, [](Peer &p) { p.channel.end(p.channel.begin(p.layer(), 9)); }},
        {"hello again", 8, [](Peer &p) { kdp::connection::hello(p.channel, home, 1, "again"); }},
        {"a buffer that can shrink", 5, [](Peer &p) { kdp::connection::create_shm_buffer(p.channel, home, 50, Peer::memory(4, 4, 0, 0), 0, 4, 4, 16, argb); }},
        {"a buffer that is too small", 5, [](Peer &p) { kdp::connection::create_shm_buffer(p.channel, home, 50, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 4, 5, 16, argb); }},
        {"an offset past the end", 5, [](Peer &p) { kdp::connection::create_shm_buffer(p.channel, home, 50, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0xfffffff0, 4, 4, 16, argb); }},
        {"a short stride", 5, [](Peer &p) { kdp::connection::create_shm_buffer(p.channel, home, 50, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 4, 4, 12, argb); }},
        {"an unknown format", 5, [](Peer &p) { kdp::connection::create_shm_buffer(p.channel, home, 50, Peer::memory(4, 4, 0, F_SEAL_SHRINK), 0, 4, 4, 16, 7); }},
        {"a pipe as memory", 5, [](Peer &p) {
             int ends[2];
             CHECK(pipe2(ends, O_CLOEXEC) == 0);
             const kdp::UniqueFd other(ends[1]);
             kdp::connection::create_shm_buffer(p.channel, home, 50, kdp::UniqueFd(ends[0]), 0, 4, 4, 16, argb);
         }},
        {"a panel without the role", 6, [](Peer &p) { p.window(p.layer(), 16); }},
        {"a level without the role", 6, [](Peer &p) { kdp::window::set_level(p.channel, p.window(p.layer()), 9); }},
        {"a place without the role", 6, [](Peer &p) { kdp::window::set_place(p.channel, p.window(p.layer()), 9, 9); }},
        {"a wish for a place without the role", 6, [](Peer &p) { kdp::window::ask_place(p.channel, p.window(p.layer()), 9, 9, 9, 9, 3, 3); }},
        {"a token that is easy to guess", 5, [](Peer &p) { kdp::window::share(p.channel, p.window(p.layer()), "short"); }},
        {"a token with a space", 5, [](Peer &p) { kdp::window::join(p.channel, p.window(p.layer()), "0123456789 abcdef"); }},
        {"a class without an end", 5, [](Peer &p) { kdp::window::set_class(p.channel, p.window(p.layer()), "", std::string(4097, 'a'), "", ""); }},
        {"a machine without an end", 5, [](Peer &p) { kdp::window::set_class(p.channel, p.window(p.layer()), "", "", "", std::string(4097, 'a')); }},
        {"a token without an end", 5, [](Peer &p) { kdp::window::join(p.channel, p.window(p.layer()), std::string(129, 'a')); }},
        {"a token of another window", 5,
         [](Peer &p) {
             kdp::window::share(p.channel, p.window(p.layer()), "0123456789abcdef");
             kdp::window::share(p.channel, p.window(p.layer()), "0123456789abcdef");
         }},
        {"a wish for an order without the role", 6, [](Peer &p) { kdp::window::ask_order(p.channel, p.window(p.layer()), 0, 0, 0); }},
        {"the keys without the role", 6, [](Peer &p) { kdp::window::set_keys(p.channel, p.window(p.layer()), 0); }},
        {"hints without the role", 6, [](Peer &p) { kdp::window::set_hints(p.channel, p.window(p.layer()), 1); }},
        {"a dock without the role", 6, [](Peer &p) { kdp::window::set_dock(p.channel, p.window(p.layer()), 0, 15, 0, 0, 0, 0, 0, 0, 0); }},
        {"the desk without the role", 6, [](Peer &p) { kdp::connection::get_desk(p.channel, home, 77); }},
        {"the clipboard without the role", 6, [](Peer &p) { kdp::seat::watch_selection(p.channel, p.seat(), 1); }},
        {"an unknown window", 5, [](Peer &p) { p.window(p.layer(), 3); }},
        {"two windows in one layer", 5, [](Peer &p) {
             const uint32_t layer = p.layer();
             p.window(layer);
             p.window(layer);
         }},
        {"a window layer without its window", 8, [](Peer &p) {
             const uint32_t layer = p.layer();
             p.window(layer);
             kdp::layer::destroy(p.channel, layer);
         }},
        {"placing its own window", 5, [](Peer &p) {
             const uint32_t layer = p.layer();
             p.window(layer);
             kdp::transaction::set_property(p.channel, p.transaction(), layer, 1, 40);
         }},
        {"a parent for a window", 5, [](Peer &p) {
             const uint32_t layer = p.layer();
             p.window(layer);
             kdp::transaction::set_parent(p.channel, p.transaction(), layer, p.layer());
         }},
        {"an answer to nothing", 5, [](Peer &p) { kdp::window::ack_configure(p.channel, p.window(p.layer()), 123456); }},
        {"an unknown property", 5, [](Peer &p) { kdp::transaction::set_property(p.channel, p.transaction(), p.layer(), 11, 1); }},
        {"a size out of the world", 5, [&](Peer &p) { kdp::transaction::set_size(p.channel, p.transaction(), p.layer(), bad, 1); }},
        {"a spring without stiffness", 5, [](Peer &p) { kdp::transaction::animate_spring(p.channel, p.transaction(), p.layer(), 1, 1, 0, 1, 0, 0, 0); }},
        {"a curve of a day", 5, [](Peer &p) { kdp::transaction::animate_curve(p.channel, p.transaction(), p.layer(), 1, 1, 0xffffffff, 0, 0, 1, 1, 0); }},
        {"a colour brighter than white", 5, [](Peer &p) { kdp::transaction::set_color(p.channel, p.transaction(), p.layer(), 2, 0, 0, 1); }},
        {"half a pane", 5, [](Peer &p) {
             const std::array<float, 3> part{1, 2, 3};
             kdp::transaction::set_panes(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(part)));
         }},
        {"a pane out of the world", 5, [&](Peer &p) {
             const std::array<float, 4> pane{0, 0, bad, 10};
             kdp::transaction::set_panes(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(pane)));
         }},
        {"a pane of nothing", 5, [](Peer &p) {
             const std::array<float, 4> pane{0, 0, std::numeric_limits<float>::quiet_NaN(), 10};
             kdp::transaction::set_panes(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(pane)));
         }},
        {"too many panes", 5, [](Peer &p) {
             const std::vector<float> panes(4 * 1025, 1);
             kdp::transaction::set_panes(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(panes)));
         }},
        {"half a changed part", 5, [](Peer &p) {
             const std::array<int32_t, 3> part{1, 2, 3};
             const uint32_t change = p.transaction();
             const uint32_t layer = p.layer();
             kdp::transaction::set_buffer(p.channel, change, layer, p.buffer(4, 4, 0), 1);
             kdp::transaction::set_changed(p.channel, change, layer, std::as_bytes(std::span(part)));
         }},
        {"a changed part turned inside out", 5, [](Peer &p) {
             const std::array<int32_t, 4> part{1, 1, -1, 2};
             const uint32_t change = p.transaction();
             const uint32_t layer = p.layer();
             kdp::transaction::set_buffer(p.channel, change, layer, p.buffer(4, 4, 0), 1);
             kdp::transaction::set_changed(p.channel, change, layer, std::as_bytes(std::span(part)));
         }},
        {"too many changed parts", 5, [](Peer &p) {
             const std::vector<int32_t> parts(4 * 65, 1);
             const uint32_t change = p.transaction();
             const uint32_t layer = p.layer();
             kdp::transaction::set_buffer(p.channel, change, layer, p.buffer(4, 4, 0), 1);
             kdp::transaction::set_changed(p.channel, change, layer, std::as_bytes(std::span(parts)));
         }},
        {"half an opaque part", 5, [](Peer &p) {
             const std::array<int32_t, 5> part{1, 2, 3, 4, 5};
             kdp::transaction::set_opaque(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(part)));
         }},
        {"an opaque part turned inside out", 5, [](Peer &p) {
             const std::array<int32_t, 4> part{1, 1, 2, -1};
             kdp::transaction::set_opaque(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(part)));
         }},
        {"too many opaque parts", 5, [](Peer &p) {
             const std::vector<int32_t> parts(4 * 65, 1);
             kdp::transaction::set_opaque(p.channel, p.transaction(), p.layer(), std::as_bytes(std::span(parts)));
         }},
        {"opaque parts of a layer that is not there", 2, [](Peer &p) { kdp::transaction::set_opaque(p.channel, p.transaction(), 4000, {}); }},
        {"changed parts of no buffer", 8, [](Peer &p) { kdp::transaction::set_changed(p.channel, p.transaction(), p.layer(), {}); }},
        {"changed parts of a buffer taken away", 8, [](Peer &p) {
             const uint32_t change = p.transaction();
             const uint32_t layer = p.layer();
             kdp::transaction::set_buffer(p.channel, change, layer, p.buffer(4, 4, 0), 1);
             kdp::transaction::set_buffer(p.channel, change, layer, 0, 1);
             kdp::transaction::set_changed(p.channel, change, layer, {});
         }},
        {"edges on both sides", 5, [](Peer &p) { kdp::window::begin_resize(p.channel, p.window(p.layer()), 1, 5); }},
        {"an endless popup", 5, [](Peer &p) {
             const uint32_t parent = p.window(p.layer());
             kdp::window::set_popup(p.channel, p.window(p.layer(), 2), parent, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 10, 10);
         }},
        {"a type of two lines", 5, [](Peer &p) { p.source({"text/plain\ntext/html"}); }},
        {"a thousand types", 7, [](Peer &p) { p.source(std::vector<std::string>(1000, "text/plain")); }},
        {"a source without a seat", 2, [](Peer &p) { kdp::seat::set_selection(p.channel, p.seat(), 1, 0, 99); }},
        {"a third clipboard", 5, [](Peer &p) { kdp::seat::set_selection(p.channel, p.seat(), 3, 0, 0); }},
        {"a connection for a friend", 6, [](Peer &p) {
             int pair[2];
             CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
             const kdp::UniqueFd rest(pair[1]);
             kdp::connection::open_connection(p.channel, home, kdp::UniqueFd(pair[0]), 0, 0);
         }},
        {"two seats", 8, [](Peer &p) {
             p.seat();
             p.seat();
         }},
        {"too many layers", 7, [](Peer &p) {
             for (int i = 0; i < 4097; ++i) {
                 p.layer();
                 if (i % 500 == 0) {
                     p.talk();
                 }
             }
         }},
        {"too much memory", 7, [](Peer &p) {
             kdp::UniqueFd file(memfd_create("test", MFD_CLOEXEC | MFD_ALLOW_SEALING));
             CHECK(ftruncate(file.get(), 200 << 20) == 0);
             fcntl(file.get(), F_ADD_SEALS, F_SEAL_SHRINK);
             for (uint32_t i = 0; i < 3; ++i) {
                 kdp::connection::create_shm_buffer(p.channel, home, 50 + i, kdp::UniqueFd(dup(file.get())), 0, 7000, 7000, 28000, argb);
                 p.talk();
             }
         }},
    };
    for (const Mistake &mistake : mistakes) {
        Peer peer(world);
        CHECK(peer.open);
        mistake.make(peer);
        for (int i = 0; i < 40 && peer.open; ++i) {
            peer.talk();
        }
        if (peer.last("error").a != mistake.code || peer.open) {
            check::fail(__FILE__, __LINE__, std::string(mistake.name) + ": error " + std::to_string(peer.last("error").a) + ", wanted " + std::to_string(mistake.code));
        }
        CHECK(world.engine.server().clients() == 1);
    }
    kdp::connection::sync(good.peer.channel, home, 5);
    good.peer.talk();
    CHECK(good.peer.open && good.peer.last("done").a == 5);
    world.step();
    CHECK(is(world, 150, 120, {255, 0, 0}));
}

CASE("copied text goes from one client to another")
{
    World world;
    Shown from(world);
    const uint32_t fromSeat = from.peer.seat();
    from.peer.talk();
    CHECK(from.peer.last("selection").b == 0);
    const uint32_t early = from.peer.source({"text/plain"});
    kdp::seat::set_selection(from.peer.channel, fromSeat, 1, 4711, early);
    from.peer.talk();
    CHECK(from.peer.count("cancelled") == 1);

    BackendEvents &input = world.screen.input();
    input.pointerPlaced(world.now, 0.5f, 0.5f);
    input.pointerButton(world.now, 0x110, true);
    input.pointerButton(world.now, 0x110, false);
    from.peer.talk();
    const uint32_t source = from.peer.source({"text/plain", "text/html"});
    kdp::seat::set_selection(from.peer.channel, fromSeat, 1, from.peer.last("press").a, source);
    from.peer.talk();
    CHECK(from.peer.last("selection").a == 1 && from.peer.last("selection").b != 0);

    Shown to(world);
    const uint32_t toSeat = to.peer.seat();
    to.peer.talk();
    const auto offers = [&] {
        std::vector<Heard> found;
        std::ranges::copy_if(to.peer.heard, std::back_inserter(found), [](const Heard &one) {
            return one.what == "selection";
        });
        return found;
    };
    CHECK(offers().size() == 2 && offers()[0].a == 1 && offers()[0].b != 0 && offers()[1].b == 0);
    const uint32_t number = offers()[0].b;
    const auto ask = [&](uint32_t which, const char *type) {
        int ends[2];
        CHECK(pipe2(ends, O_CLOEXEC | O_NONBLOCK) == 0);
        const kdp::UniqueFd out(ends[0]);
        kdp::seat::receive(to.peer.channel, toSeat, 1, which, type, kdp::UniqueFd(ends[1]));
        to.peer.talk();
        from.peer.talk();
        char text[16];
        const ssize_t size = read(out.get(), text, sizeof(text));
        return size < 0 ? std::string("open") : std::string(text, static_cast<size_t>(size));
    };
    CHECK(ask(number, "text/html") == "hello");
    CHECK(from.peer.count("send text/html") == 1);
    kdp::connection::sync(from.peer.channel, home, 77);
    CHECK(from.peer.channel.flush());
    CHECK(ask(number, "text/html") == "hello");
    CHECK(ask(number, "image/png").empty());
    CHECK(ask(number + 1, "text/html").empty());

    kdp::source::destroy(from.peer.channel, source);
    from.peer.talk();
    to.peer.talk();
    CHECK(to.peer.last("selection").a == 1 && to.peer.last("selection").b == 0);
    CHECK(ask(number, "text/html").empty());
}

CASE("the windows of a client that is gone leave the screen")
{
    World world;
    {
        Shown shown(world);
        CHECK(is(world, 150, 120, {255, 0, 0}));
    }
    world.step();
    world.step();
    CHECK(world.engine.server().clients() == 0);
    CHECK(is(world, 150, 120, {0, 0, 0}));
}

CASE("a client that does not listen is dropped and holds up nobody")
{
    World world;
    Peer deaf(world);
    Peer good(world);
    for (uint32_t i = 0; i < 400000 && world.engine.server().clients() == 2; ++i) {
        kdp::connection::sync(deaf.channel, home, i);
        if (i % 64 == 0) {
            deaf.channel.flush();
            world.loop.turn(0);
        }
    }
    CHECK(world.engine.server().clients() == 1);
    kdp::connection::sync(good.channel, home, 9);
    good.talk();
    CHECK(good.last("done").a == 9);
}

CASE("a screen can go and come back while a client waits for its frame")
{
    World world;
    Shown shown(world);
    kdp::transaction::commit(shown.peer.channel, shown.change, 8);
    shown.peer.talk();
    CHECK(world.screen.waiting());
    world.screen.unplug();
    shown.peer.talk();
    CHECK(shown.peer.last("output gone").a == 1);
    CHECK(shown.peer.last("presented").a == 8);
    kdp::transaction::commit(shown.peer.channel, shown.change, 9);
    shown.peer.talk();
    CHECK(shown.peer.last("presented").a == 8);
    world.screen.plug({500, 400, 120000});
    shown.peer.talk();
    CHECK(shown.peer.last("output").x == 500);
    world.step();
    shown.peer.talk();
    CHECK(shown.peer.last("presented").a == 9);
    CHECK(is(world, 150, 120, {255, 0, 0}));
}

CASE("programs that answer a frame one after the other are all in the next one")
{
    Headless::Shape even{400, 300, 2000};
    even.handover = 1000000;
    World world(even);
    world.now = monotonicNow();
    Shown first(world, 40, 40);
    Shown second(world, 40, 40);
    const auto live = [&](Nanoseconds end) {
        while (monotonicNow() < end && !world.screen.waiting()) {
            world.now = monotonicNow();
            world.loop.turn(1000000);
        }
        return world.screen.waiting();
    };
    const auto paint = [&](Shown &program, uint32_t serial, Color color) {
        kdp::transaction::set_color(program.peer.channel, program.change, program.root, color.red, color.green, color.blue, 1);
        kdp::transaction::commit(program.peer.channel, program.change, serial);
        program.peer.channel.flush();
    };
    const auto show = [&] {
        world.now = monotonicNow();
        world.screen.show(world.now);
        return world.now;
    };
    Nanoseconds shown = 0;
    for (uint32_t frame = 0; frame < 6; ++frame) {
        paint(first, 10 + frame, {1, 0, frame / 10.0f, 1});
        CHECK(live(monotonicNow() + 2000000000));
        shown = show();
    }
    world.settle();
    first.peer.talk();
    paint(first, 20, {0, 1, 0, 1});
    CHECK(!live(shown + 100000000));
    first.peer.talk();
    CHECK(first.peer.last("drawn").a == 15);
    paint(second, 30, {0, 0, 1, 1});
    CHECK(live(shown + 2000000000));
    first.peer.talk();
    second.peer.talk();
    CHECK(first.peer.last("drawn").a == 20 && second.peer.last("drawn").a == 30);
    CHECK(first.peer.last("drawn").time == static_cast<uint64_t>(shown + 500000000));
    CHECK(second.peer.last("drawn").time == first.peer.last("drawn").time);
    CHECK(first.peer.last("presented").a == 15);
    show();
    first.peer.talk();
    second.peer.talk();
    CHECK(first.peer.last("presented").a == 20 && second.peer.last("presented").a == 30);
}

namespace
{
struct Trusted {
    explicit Trusted(World &world, uint32_t roles = 1 | 4)
        : peer(world, socket(world, roles))
    {
        kdp::connection::hello(peer.channel, home, kdp::kdp_version, "trusted");
        peer.talk();
    }
    static kdp::UniqueFd socket(World &world, uint32_t roles)
    {
        int pair[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
        CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), roles));
        return kdp::UniqueFd(pair[1]);
    }
    Peer peer;
};

struct Film final : Buffer {
    uint32_t width() const override { return 400; }
    uint32_t height() const override { return 300; }
    const DmaBuffer *dma() const override { return &picture; }
    const DmaTexture *dmaTexture() const override { return &texture; }
    DmaBuffer picture{400, 300, xrgb, 0, 1};
    DmaTexture texture;
};
}

CASE("a warm screen is drawn, also under a picture that fills it")
{
    Headless::Shape shape{400, 300, 60000};
    shape.direct = true;
    World world(shape, 1.0f, {}, "us", false);
    Desktop &desktop = world.engine.desktop();
    constexpr LayerId layer = 1u << 30;
    CHECK(desktop.scene().create(layer));
    desktop.scene().showAtTop(layer);
    desktop.scene().apply({SetBuffer{layer, std::make_shared<Film>(), 1}}, world.now);
    desktop.changed();
    world.rest();
    CHECK(world.screen.directPicture());
    Trusted trusted(world);
    const uint32_t screens = trusted.peer.screens();
    for (const auto &[kelvin, direct] : {std::pair{4500u, false}, std::pair{6500u, true}}) {
        kdp::screens::set_warmth(trusted.peer.channel, screens, kelvin, 0);
        trusted.peer.talk();
        world.rest();
        CHECK(bool(world.screen.directPicture()) == direct);
    }
    desktop.scene().destroy(layer);
}

CASE("a picture that fills the screen is shown without drawing, and drawing goes on after it")
{
    Headless::Shape shape{400, 300, 60000};
    shape.direct = true;
    World world(shape);
    Shown shown(world);
    world.rest();
    Desktop &desktop = world.engine.desktop();
    constexpr LayerId layer = 1u << 30;
    auto one = std::make_shared<Film>();
    auto two = std::make_shared<Film>();
    const auto put = [&](const std::shared_ptr<Buffer> &buffer) {
        desktop.scene().apply({SetBuffer{layer, buffer, 1}}, world.now);
        desktop.changed();
    };
    CHECK(desktop.scene().create(layer));
    desktop.scene().showAtTop(layer);
    desktop.scene().apply({SetOrder{layer, 1000}}, world.now);
    CHECK(world.engine.directFrames() == 0 && !world.screen.directPicture());

    put(one);
    CHECK(world.step());
    CHECK(world.screen.directPicture() == one.get() && world.engine.directFrames() == 1);
    CHECK(!world.step());
    put(two);
    world.settle();
    CHECK(world.screen.waiting() && one.use_count() == 2);
    CHECK(world.step());
    CHECK(world.screen.directPicture() == two.get() && world.engine.directFrames() == 2);
    CHECK(one.use_count() == 1 && two.use_count() > 1);

    kdp::transaction::commit(shown.peer.channel, shown.change, 9);
    shown.peer.talk();
    world.step();
    shown.peer.talk();
    CHECK(shown.peer.last("presented").a == 9 && world.screen.directPicture() == two.get());

    desktop.scene().destroy(layer);
    shown.peer.colored(shown.change, shown.root, 200, 100, {0, 1, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 10);
    shown.peer.talk();
    CHECK(world.step());
    CHECK(!world.screen.directPicture());
    CHECK(is(world, 150, 120, {0, 255, 0}) && is(world, 20, 20, {0, 0, 0}));
    world.rest();
    CHECK(two.use_count() == 1);
    const long long direct = world.engine.directFrames();
    kdp::transaction::commit(shown.peer.channel, shown.change, 11);
    shown.peer.talk();
    CHECK(world.step());
    CHECK(is(world, 150, 120, {0, 255, 0}) && world.engine.directFrames() == direct);
}

CASE("a picture shown alone stays on the screen while only the pointer rides over it")
{
    Headless::Shape shape{400, 300, 60000};
    shape.direct = shape.rides = true;
    World world(shape);
    Desktop &desktop = world.engine.desktop();
    constexpr LayerId layer = 1u << 30;
    auto film = std::make_shared<Film>();
    CHECK(desktop.scene().create(layer));
    desktop.scene().showAtTop(layer);
    desktop.scene().apply({SetBuffer{layer, film, 1}}, world.now);
    desktop.changed();
    auto &input = world.screen.input();
    input.pointerPlaced(world.now, 0.5f, 0.5f);
    for (int i = 0; i < 80 && world.step(); ++i) { }
    CHECK(world.screen.pointerApart() && world.screen.directPicture() == film.get());
    const long long frames = world.engine.directFrames();
    for (const float place : {0.3f, 0.7f}) {
        input.pointerPlaced(world.now, place, place);
        CHECK(world.step());
        CHECK(!world.step());
        CHECK(world.screen.directPicture() == film.get() && film.use_count() > 2);
    }
    CHECK(world.engine.directFrames() == frames);
    desktop.scene().destroy(layer);
    desktop.changed();
    world.rest();
    CHECK(!world.screen.directPicture() && film.use_count() == 1);
}

CASE("a console switch stops drawing and everything is drawn after it")
{
    World world;
    Shown shown(world);
    world.step();
    BackendEvents &events = world.screen.input();
    events.activeChanged(false);
    kdp::transaction::commit(shown.peer.channel, shown.change, 8);
    shown.peer.talk();
    CHECK(!world.step());
    events.activeChanged(true);
    CHECK(world.step());
    shown.peer.talk();
    CHECK(shown.peer.last("presented").a == 8);
}

CASE("a bridge that asks for an impossible place or order is told so")
{
    struct Mistake {
        const char *name;
        uint32_t code;
        std::function<void(Peer &, uint32_t)> make;
    };
    const float bad = 1e30f;
    const std::vector<Mistake> mistakes = {
        {"a place out of the world", 5, [&](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, bad, 0, 1, 1, 3, 3); }},
        {"a length below nothing", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, -1, 12, 3); }},
        {"nothing asked", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, 1, 0, 3); }},
        {"only a tool", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, 1, 16, 3); }},
        {"an unknown part", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, 1, 33, 3); }},
        {"both edges", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, 1, 3, 5); }},
        {"an unknown gravity", 5, [](Peer &p, uint32_t id) { kdp::window::ask_place(p.channel, id, 0, 0, 1, 1, 3, 17); }},
        {"an unknown order", 5, [](Peer &p, uint32_t id) { kdp::window::ask_order(p.channel, id, 5, 0, 0); }},
        {"an unknown asker", 5, [](Peer &p, uint32_t id) { kdp::window::ask_order(p.channel, id, 0, 0, 3); }},
        {"an unknown sibling", 2, [](Peer &p, uint32_t id) { kdp::window::ask_order(p.channel, id, 0, 99, 0); }},
    };
    for (const auto &[name, code, make] : mistakes) {
        World world;
        Trusted bridge(world, 2);
        const uint32_t window = bridge.peer.window(bridge.peer.layer());
        kdp::window::ask_place(bridge.peer.channel, window, 0, 0, 1, 1, 31, 16);
        kdp::window::ask_order(bridge.peer.channel, window, 4, window, 2);
        bridge.peer.talk();
        CHECK(bridge.peer.open);
        make(bridge.peer, window);
        bridge.peer.talk();
        if (bridge.peer.open || bridge.peer.count("error") != 1 || bridge.peer.last("error").a != code) {
            std::fprintf(stderr, "%s was not refused\n", name);
            ++check::failures;
        }
    }
}

CASE("locking covers the last presented desktop and revokes input and capture")
{
    World world;
    Shown desktop(world);
    const auto desktopSeat = desktop.peer.seat();
    desktop.peer.talk();
    auto &input = world.screen.input();
    input.pointerPlaced(world.now, 0.4f, 0.4f);
    input.pointerButton(world.now, BTN_LEFT, true);
    input.pointerButton(world.now, BTN_LEFT, false);
    desktop.peer.talk();
    const auto desktopSource = desktop.peer.source({"text/plain"});
    kdp::seat::set_selection(desktop.peer.channel, desktopSeat, 1, desktop.peer.last("press").a, desktopSource);
    desktop.peer.talk();
    const auto selection = desktop.peer.last("selection").b;
    CHECK(selection != 0);
    Trusted shell(world, 1);
    const auto desk = shell.peer.desk();
    const uint32_t shortcuts[][4]{{1, 'A', 0, 10}, {1u | (1u << 31), 'B', 0, 20}};
    kdp::desk::set_shortcuts(shell.peer.channel, desk, std::as_bytes(std::span(shortcuts)));
    shell.peer.talk();
    Trusted locker(world, 8);
    const auto lock = locker.peer.lock();
    Trusted capture(world, 4);
    const auto camera = capture.peer.capture();
    CHECK(is(world, 150, 120, {255, 0, 0}));
    kdp::transaction::commit(desktop.peer.channel, desktop.change, 2);
    desktop.peer.talk();
    CHECK(world.screen.waiting());
    kdp::lock::begin(locker.peer.channel, lock);
    locker.peer.talk();
    CHECK(locker.peer.last("lock").a == 1);
    CHECK(world.step());
    locker.peer.talk();
    CHECK(locker.peer.last("lock").a == 1);
    CHECK(is(world, 150, 120, {255, 0, 0}));
    CHECK(world.step());
    locker.peer.talk();
    CHECK(locker.peer.last("lock").a == 2);
    CHECK(is(world, 150, 120, {0, 0, 0}));

    kdp::capture::area(capture.peer.channel, camera, 7, Peer::memory(16, 16, 0xabcdef, F_SEAL_SHRINK),
                       16, 16, 64, 140, 110, 1, 0);
    capture.peer.talk();
    CHECK(capture.peer.last("capture failed").a == 7);
    CHECK(capture.peer.count("captured") == 0);
    input.keyChanged(world.now, KEY_A, true);
    input.keyChanged(world.now, KEY_A, false);
    desktop.peer.talk();
    CHECK(desktop.peer.count("key down") + desktop.peer.count("key up") == 0);

    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    Peer greeter(world, kdp::UniqueFd(pair[0]));
    kdp::lock::attach(locker.peer.channel, lock, kdp::UniqueFd(pair[1]));
    locker.peer.talk();
    kdp::connection::hello(greeter.channel, home, kdp::kdp_version, "fake greeter");
    const auto greeterSeat = greeter.seat();
    const auto layer = greeter.layer();
    const auto window = greeter.window(layer);
    const auto paint = greeter.transaction();
    greeter.talk();
    greeter.answer(window);
    kdp::window::set_place(greeter.channel, window, 100, 100);
    greeter.colored(paint, layer, 200, 100, {0, 0, 1, 1});
    kdp::transaction::commit(greeter.channel, paint, 1);
    greeter.talk();
    world.rest();
    CHECK(is(world, 150, 120, {0, 0, 255}));
    int pipeEnds[2];
    CHECK(pipe2(pipeEnds, O_CLOEXEC | O_NONBLOCK) == 0);
    const kdp::UniqueFd reader(pipeEnds[0]);
    kdp::seat::receive(greeter.channel, greeterSeat, 1, selection, "text/plain", kdp::UniqueFd(pipeEnds[1]));
    greeter.talk();
    desktop.peer.talk();
    char clipboard[16];
    CHECK(read(reader.get(), clipboard, sizeof(clipboard)) == 0);
    CHECK(desktop.peer.count("send text/plain") == 0);
    Shown interloper(world);
    interloper.peer.seat();
    interloper.peer.talk();
    const auto keys = (greeter.count("key down") + greeter.count("key up"));
    input.keyChanged(world.now, KEY_A, true);
    input.keyChanged(world.now, KEY_A, false);
    greeter.talk();
    desktop.peer.talk();
    interloper.peer.talk();
    CHECK((greeter.count("key down") + greeter.count("key up")) == keys + 2);
    shell.peer.talk();
    CHECK(shell.peer.count("shortcut") == 0);
    input.keyChanged(world.now, KEY_B, true);
    input.keyChanged(world.now, KEY_B, false);
    shell.peer.talk();
    greeter.talk();
    CHECK(shell.peer.count("shortcut") == 2);
    CHECK(shell.peer.last("shortcut").a == 20);
    CHECK(shell.peer.last("shortcut").b == (1u << 31));
    CHECK((greeter.count("key down") + greeter.count("key up")) == keys + 2);
    CHECK(desktop.peer.count("key down") + desktop.peer.count("key up") == 0);
    CHECK(interloper.peer.count("key down") + interloper.peer.count("key up") == 0);
    CHECK(is(world, 150, 120, {0, 0, 255}));

    greeter.channel.close();
    world.rest();
    CHECK(is(world, 150, 120, {0, 0, 0}));
    locker.peer.channel.close();
    world.rest();
    Trusted replacement(world, 8);
    const auto recovered = replacement.peer.lock();
    CHECK(replacement.peer.last("lock").a == 2);
    CHECK(is(world, 150, 120, {0, 0, 0}));
    input.keyChanged(world.now, KEY_A, true);
    input.keyChanged(world.now, KEY_A, false);
    desktop.peer.talk();
    CHECK(desktop.peer.count("key down") + desktop.peer.count("key up") == 0);
    kdp::lock::end(replacement.peer.channel, recovered);
    replacement.peer.talk();
    CHECK(replacement.peer.last("error").a == 8);
    CHECK(world.engine.desktop().locked());
}

struct Acting {
    explicit Acting(World &world)
    {
        effects::Props props;
        props.speed = [this] {
            return speed;
        };
        props.colour = [](bool) {
            return Color{0, 0, 1, 1};
        };
        world.engine.desktop().theatre().furnish(std::move(props));
    }
    double speed = 1;
};

CASE("the lock screen's last picture never lets the desktop through")
{
    World world;
    Shown desktop(world);
    Acting acting(world);
    CHECK(is(world, 150, 120, {255, 0, 0}));
    Trusted locker(world, 8);
    const auto lock = locker.peer.lock();
    kdp::lock::begin(locker.peer.channel, lock);
    locker.peer.talk();
    world.rest();
    uint32_t greeterLayer = 0;
    uint32_t greeterPaint = 0;
    const auto greet = [&] {
        int pair[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
        auto greeter = std::make_unique<Peer>(world, kdp::UniqueFd(pair[0]));
        kdp::lock::attach(locker.peer.channel, lock, kdp::UniqueFd(pair[1]));
        locker.peer.talk();
        kdp::connection::hello(greeter->channel, home, kdp::kdp_version, "fake greeter");
        const auto layer = greeterLayer = greeter->layer();
        const auto window = greeter->window(layer);
        const auto paint = greeterPaint = greeter->transaction();
        greeter->talk();
        greeter->answer(window);
        kdp::window::set_place(greeter->channel, window, 100, 100);
        greeter->colored(paint, layer, 40, 40, {0, 0, 1, 1});
        kdp::transaction::commit(greeter->channel, paint, 1);
        greeter->talk();
        world.step();
        world.step();
        return greeter;
    };
    const auto pass = [&](int milliseconds) {
        for (const Nanoseconds end = world.now + Nanoseconds{milliseconds} * 1000000; world.now < end;) {
            world.step();
        }
    };
    auto greeter = greet();
    CHECK(is(world, 110, 110, {0, 0, 0}, 40));
    CHECK(is(world, 200, 150, {0, 0, 0}));
    pass(300);
    CHECK(is(world, 110, 110, {0, 0, 255}));
    greeter->channel.close();
    for (int i = 0; i < 40; ++i) {
        world.step();
        CHECK(is(world, 200, 150, {0, 0, 0}));
        CHECK(is(world, 110, 110, {0, 0, 255}));
    }
    pass(1000);
    CHECK(is(world, 110, 110, {0, 0, 0}));
    CHECK(world.engine.desktop().locked());

    greeter = greet();
    pass(300);
    CHECK(is(world, 110, 110, {0, 0, 255}));
    kdp::lock::end(locker.peer.channel, lock);
    locker.peer.talk();
    CHECK(!world.engine.desktop().locked());
    greeter->colored(greeterPaint, greeterLayer, 40, 40, {0, 1, 1, 1});
    kdp::transaction::commit(greeter->channel, greeterPaint, 2);
    greeter->talk();
    pass(50);
    CHECK(is(world, 150, 120, {0, 0, 0}));
    pass(50);
    CHECK(!is(world, 110, 110, {0, 0, 255}, 20) && !is(world, 110, 110, {255, 0, 0}, 20));
    pass(400);
    CHECK(is(world, 110, 110, {255, 0, 0}) && is(world, 150, 120, {255, 0, 0}));
    greeter->channel.close();
    pass(50);
    CHECK(is(world, 110, 110, {255, 0, 0}));

    for (const int early : {0, 100, 990}) {
        kdp::lock::begin(locker.peer.channel, lock);
        locker.peer.talk();
        world.rest();
        greeter = greet();
        pass(300);
        greeter->channel.close();
        pass(early);
        kdp::lock::end(locker.peer.channel, lock);
        locker.peer.talk();
        CHECK(!world.engine.desktop().locked());
        pass(50);
        CHECK(is(world, 150, 120, {0, 0, 0}));
        pass(450);
        CHECK(is(world, 150, 120, {255, 0, 0}));
    }
}

CASE("the lock role is exclusive and can only unlock in order")
{
    World world;
    Peer app(world);
    app.lock();
    CHECK(app.last("error").a == 6);
    Trusted first(world, 8);
    const auto lock = first.peer.lock();
    Trusted second(world, 8);
    second.peer.lock();
    CHECK(second.peer.last("error").a == 6);
    kdp::lock::begin(first.peer.channel, lock);
    first.peer.talk();
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    kdp::UniqueFd greeter(pair[0]);
    kdp::lock::attach(first.peer.channel, lock, kdp::UniqueFd(pair[1]));
    first.peer.talk();
    CHECK(first.peer.last("lock").a == 1);
    world.rest();
    CHECK(world.engine.desktop().locked());
    kdp::lock::end(first.peer.channel, lock);
    first.peer.talk();
    CHECK(first.peer.last("lock").a == 0);
    CHECK(!world.engine.desktop().locked());
}

CASE("idle watches report one transition and only visible inhibitors apply")
{
    World world({400, 300, 60000}, 1.0f, {}, "us", false);
    Peer watch(world);
    const auto id = watch.idle();
    kdp::idle::watch(watch.channel, id, 25, 0);
    watch.talk();
    auto wait = [&] {
        const auto until = monotonicNow() + 80000000;
        while (monotonicNow() < until) {
            world.loop.turn(until - monotonicNow());
        }
        watch.talk();
    };
    wait();
    CHECK(watch.count("idle") == 1);
    wait();
    CHECK(watch.count("idle") == 1);
    auto &input = world.screen.input();
    input.pointerMoved(world.now, 1, 1);
    input.pointerMoved(world.now, 1, 1);
    watch.talk();
    CHECK(watch.count("resume") == 1);
    Shown shown(world);
    const auto visible = shown.peer.idle();
    kdp::idle::inhibit(shown.peer.channel, visible, shown.root);
    shown.peer.talk();
    const auto raw = watch.idle();
    kdp::idle::watch(watch.channel, raw, 25, 1);
    watch.talk();
    CHECK(watch.count("idle") == watch.count("resume"));
    const auto before = watch.count("idle");
    wait();
    CHECK(watch.count("idle") == before + 1);
    CHECK(watch.last("idle").object == raw);
    const auto hidden = shown.peer.layer();
    const auto hiddenInhibitor = shown.peer.idle();
    kdp::idle::inhibit(shown.peer.channel, hiddenInhibitor, hidden);
    kdp::idle::destroy(shown.peer.channel, visible);
    shown.peer.talk();
    wait();
    CHECK(watch.count("idle") == before + 2);
    CHECK(watch.last("idle").object == id);
    const auto resumed = watch.count("resume");
    kdp::idle::poke(shown.peer.channel, hiddenInhibitor);
    shown.peer.talk();
    watch.talk();
    CHECK(watch.count("resume") == resumed + 2);
    wait();
    CHECK(watch.count("idle") == before + 4);
}

CASE("DPMS preserves the output and window and consumes the wake key")
{
    World world;
    Shown shown(world);
    shown.peer.seat();
    shown.peer.talk();
    Trusted power(world, 1);
    const auto screens = power.peer.screens();
    power.peer.talk();
    const auto panel = power.peer.last("power").a;
    CHECK(power.peer.last("power").time == 1);
    const auto placed = shown.peer.last("placed");
    const auto moves = shown.peer.count("placed");
    kdp::screens::set_power(power.peer.channel, screens, panel, 3);
    power.peer.talk();
    CHECK(power.peer.last("power").b == 3);
    CHECK(is(world, 150, 120, {0, 0, 0}));
    kdp::transaction::commit(shown.peer.channel, shown.change, 20);
    shown.peer.talk();
    CHECK(!world.step());
    auto &input = world.screen.input();
    input.keyChanged(world.now, KEY_A, true);
    input.keyChanged(world.now, KEY_A, false);
    power.peer.talk();
    CHECK(power.peer.last("power").b == 0);
    CHECK(world.step());
    shown.peer.talk();
    CHECK(shown.peer.count("key down") + shown.peer.count("key up") == 0);
    CHECK(shown.peer.count("output gone") == 0);
    CHECK(shown.peer.count("placed") == moves);
    CHECK(shown.peer.last("placed").x == placed.x && shown.peer.last("placed").y == placed.y);
    CHECK(is(world, 150, 120, {255, 0, 0}));
    input.keyChanged(world.now, KEY_B, true);
    input.keyChanged(world.now, KEY_B, false);
    shown.peer.talk();
    CHECK(shown.peer.count("key down") + shown.peer.count("key up") == 2);
}

CASE("waking a screen locked while powered off never restores the desktop frame")
{
    World world;
    Shown shown(world);
    Trusted controller(world, 9);
    const auto screens = controller.peer.screens();
    const auto lock = controller.peer.lock();
    const auto panel = controller.peer.last("power").a;
    kdp::screens::set_power(controller.peer.channel, screens, panel, 3);
    controller.peer.talk();
    CHECK(controller.peer.last("power").b == 3);
    kdp::lock::begin(controller.peer.channel, lock);
    controller.peer.talk();
    CHECK(controller.peer.last("lock").a == 2);
    CHECK(!world.step());
    auto &input = world.screen.input();
    input.pointerMoved(world.now, 10, 10);
    controller.peer.talk();
    CHECK(controller.peer.last("power").b == 0);
    CHECK(is(world, 150, 120, {0, 0, 0}));
    CHECK(world.step());
    CHECK(is(world, 150, 120, {0, 0, 0}));
    CHECK(world.engine.desktop().locked());
}

const Headless::Shape severalModes{400, 300, 60000, {"DP-3", "Maker", "Model", "MAK 1 2 3 4 5", "aa", "", 600, 340, false, {1, 2, 3}},
                                   {{400, 300, 60000, true}, {200, 150, 60000, false}, {400, 300, 30000, false}}};

CASE("the screens are told, and a mode changes in place")
{
    World world(severalModes, std::nullopt);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t output = peer.last("output").a;
    const uint32_t screens = peer.screens();
    peer.talk();
    CHECK(peer.count("screen") == 1 && peer.last("screen").b == 3);
    CHECK(peer.connectors[peer.last("screen").a] == "DP-3");
    CHECK(peer.count("mode") == 3 && peer.last("mode").time == 30000);
    CHECK(peer.last("state").b == 0 && peer.last("state").x == 1 && peer.last("state").y == 1 && peer.last("state").time == 3);
    CHECK(peer.heard.back().what == "all");

    const uint32_t name = peer.last("screen").a;
    kdp::screens::set(peer.channel, screens, name, 1, 1, 30, 20, 1.25f, 0, 1);
    kdp::screens::apply(peer.channel, screens, 7);
    peer.talk();
    CHECK(peer.last("applied").a == 7 && peer.last("applied").b == 1);
    CHECK(peer.last("state").b == 1 && peer.last("state").x == 1.25f);
    CHECK(peer.spot.x == 30 && peer.spot.y == 20);
    CHECK(peer.count("screen") == 1);
    CHECK(peer.count("output gone") == 0);
    CHECK(peer.last("output").a == output && peer.last("output").x == 160 && peer.last("output").y == 120);
    CHECK(world.engine.desktop().screens().size() == 1);
    world.engine.desktop().changed();
    CHECK(world.step());
    CHECK(world.step() || !world.screen.waiting());

    const Displays kept = Displays::parse(world.kept);
    CHECK(kept.mode(severalModes.monitor, severalModes.modes) == 1u);
    CHECK(kept.scale(severalModes.monitor, severalModes.modes[1], false) == 1.25f);
    World again(severalModes, std::nullopt, world.kept);
    Trusted next(again);
    next.peer.screens();
    next.peer.talk();
    CHECK(next.peer.last("state").b == 1 && next.peer.last("state").x == 1.25f && next.peer.spot.x == 30);
}

namespace
{
WindowId newest(World &world)
{
    struct Listener final : DeskWatcher {
        void windowChanged(WindowId id, const WindowInfo *, const WindowInfo &) override { last = std::max(last, id); }
        void windowClosed(WindowId) override {}
        void stackChanged(const std::vector<WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const Rect &) override {}
        void outlineChanged(WindowId, const Rect &) override {}
        WindowId last = 0;
    } listener;
    world.engine.desktop().watch(listener);
    world.engine.desktop().unwatch(listener);
    return listener.last;
}

constexpr Extent tall{300, 400};

std::vector<uint32_t> seen(World &world, Turn turn)
{
    const std::string path = world.directory.path + "/seen.pam";
    CHECK(world.screen.save(path));
    std::ifstream file(path, std::ios::binary);
    std::string line;
    while (std::getline(file, line) && line != "ENDHDR") { }
    const Extent panel = turned(tall, turn);
    const auto pixels = static_cast<size_t>(tall.width * tall.height);
    std::vector<uint32_t> shown(pixels);
    file.read(reinterpret_cast<char *>(shown.data()), static_cast<std::streamsize>(pixels * 4));
    CHECK(file.gcount() == static_cast<std::streamsize>(pixels * 4));
    std::vector<uint32_t> upright(pixels);
    for (int y = 0; y < tall.height; ++y) {
        for (int x = 0; x < tall.width; ++x) {
            const Box there = turned(Box{x, y, x + 1, y + 1}, tall, turn);
            upright[static_cast<size_t>(y * tall.width + x)] = shown[static_cast<size_t>(there.top * panel.width + there.left)];
        }
    }
    return upright;
}

std::string storedTurn(Turn turn)
{
    return R"([{"name":"outputs","data":[{"connectorName":"HEADLESS-1","transform":")" + std::string(nameOf(turn)) + "\"}]}]";
}

std::vector<std::vector<uint32_t>> play(Turn turn, int room)
{
    const Extent panel = turned(tall, turn);
    World world({panel.width, panel.height, 60000, {}, {}, false, room}, 1.25f, storedTurn(turn));
    std::vector<std::vector<uint32_t>> pictures;
    const auto keep = [&] {
        for (int i = 0; i < 80 && world.step(); ++i) { }
        pictures.push_back(seen(world, turn));
    };
    Shown shown(world, 150, 100, {1, 0.5f, 0, 1});
    auto &input = world.screen.input();
    input.pointerPlaced(world.now, 0.4f, 0.3f);
    keep();
    CHECK(world.screen.pointerApart() == (room > 0));
    for (const float along : {0.45f, 0.5f, 0.55f, 0.99f}) {
        input.pointerPlaced(world.now, along, along);
        world.step();
        pictures.push_back(seen(world, turn));
    }
    shown.peer.colored(shown.change, shown.root, 100, 160, {0, 0.5f, 1, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 9);
    shown.peer.talk();
    world.step();
    pictures.push_back(seen(world, turn));
    const WindowId window = newest(world);
    const Rect place = *world.engine.desktop().place(window);
    for (const float shift : {1.0f, 7.0f, 30.0f}) {
        world.engine.desktop().setPlace(window, {place.x + shift, place.y + 2 * shift});
        world.step();
        pictures.push_back(seen(world, turn));
    }
    keep();
    return pictures;
}
}

CASE("a turned screen shows the same picture, only turned, whatever moves on it")
{
    for (const int room : {64, 0}) {
        const auto straight = play(Turn::None, room);
        CHECK(std::set(straight.front().begin(), straight.front().end()).size() > 2);
        for (uint32_t kind = 1; kind < turns; ++kind) {
            const auto now = play(Turn{kind}, room);
            CHECK(now.size() == straight.size());
            for (size_t i = 0; i < now.size(); ++i) {
                size_t wrong = 0;
                for (size_t at = 0; at < now[i].size(); ++at) {
                    wrong += now[i][at] != straight[i][at];
                }
                if (wrong) {
                    std::cerr << "turn " << kind << ", picture " << i << ": " << wrong << " wrong pixels\n";
                }
                CHECK(wrong == 0);
            }
        }
    }
}

CASE("a screen turns while it runs, and the turn is kept")
{
    World world(severalModes, std::nullopt);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t screens = peer.screens();
    peer.talk();
    const uint32_t name = peer.last("screen").a;
    CHECK(peer.last("turned").a == name && peer.last("turned").b == 0 && peer.outputTurns[peer.last("output").a] == 0);
    const auto turn = [&](uint32_t to, uint32_t serial) {
        kdp::screens::turn(peer.channel, screens, name, to);
        kdp::screens::apply(peer.channel, screens, serial);
        peer.talk();
        CHECK(peer.last("applied").a == serial && peer.last("applied").b == 1);
        CHECK(peer.last("turned").b == to && peer.outputTurns[peer.last("output").a] == to);
        world.rest();
    };
    world.rest();
    Shown shown(world, 300, 200, {1, 0, 0, 1});
    turn(1, 1);
    CHECK(peer.last("output").x == 300 && peer.last("output").y == 400);
    CHECK(world.engine.desktop().screens().begin()->second.area == (Rect{0, 0, 300, 400}));
    CHECK(peer.last("state").b == 0 && peer.last("state").x == 1);
    CHECK(Displays::parse(world.kept).turn(severalModes.monitor) == Turn::Quarter);
    CHECK(world.kept.find("\"transform\": \"Rotated90\"") != std::string::npos);

    kdp::screens::set(peer.channel, screens, name, 1, 1, 0, 0, 1, 0, 1);
    kdp::screens::turn(peer.channel, screens, name, 3);
    kdp::screens::apply(peer.channel, screens, 2);
    peer.talk();
    CHECK(peer.last("applied").b == 1 && peer.last("state").b == 1 && peer.last("turned").b == 3);
    CHECK(peer.last("output").x == 150 && peer.last("output").y == 200);
    kdp::screens::set(peer.channel, screens, name, 1, 0, 0, 0, 1, 0, 1);
    kdp::screens::apply(peer.channel, screens, 3);
    peer.talk();
    CHECK(peer.last("state").b == 0 && peer.last("turned").b == 3);

    turn(2, 4);
    turn(0, 5);
    CHECK(peer.count("error") == 0);
    kdp::screens::turn(peer.channel, screens, name, 8);
    peer.talk();
    CHECK(peer.last("error").a == 5);
}

CASE("a picture that fills the screen is not shown directly while the screen is turned")
{
    Headless::Shape shape{400, 300, 60000};
    shape.direct = true;
    for (const Turn turn : {Turn::None, Turn::Half, Turn::Mirrored}) {
        World world(shape, 1.0f, storedTurn(turn), "us", false);
        Desktop &desktop = world.engine.desktop();
        constexpr LayerId layer = 1u << 30;
        CHECK(desktop.scene().create(layer));
        desktop.scene().showAtTop(layer);
        desktop.scene().apply({SetBuffer{layer, std::make_shared<Film>(), 1}}, world.now);
        desktop.changed();
        world.rest();
        CHECK(bool(world.screen.directPicture()) == (turn == Turn::None));
        desktop.scene().destroy(layer);
    }
}

CASE("settings that cannot be used leave everything as it was")
{
    Headless::Shape stubborn = severalModes;
    stubborn.refuses = true;
    World world(stubborn, std::nullopt);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t screens = peer.screens();
    peer.talk();
    const uint32_t name = peer.last("screen").a;
    const auto refused = [&](uint32_t serial) {
        kdp::screens::apply(peer.channel, screens, serial);
        peer.talk();
        CHECK(peer.last("applied").a == serial && peer.last("applied").b == 0);
        CHECK(peer.count("state") == 1);
        CHECK(world.kept.empty());
    };
    kdp::screens::set(peer.channel, screens, name, 1, 1, 0, 0, 1, 0, 1);
    refused(1);
    kdp::screens::set(peer.channel, screens, name, 0, 0, 0, 0, 1, 0, 1);
    refused(2);
    kdp::screens::set(peer.channel, screens, name, 1, 3, 0, 0, 1, 0, 1);
    refused(3);
    kdp::screens::set(peer.channel, screens, name + 1, 1, 0, 0, 0, 1, 0, 1);
    refused(4);
    kdp::screens::set(peer.channel, screens, name, 1, 0, 0, 0, 2, 0, 1);
    kdp::screens::apply(peer.channel, screens, 5);
    peer.talk();
    CHECK(peer.last("applied").b == 1 && peer.last("state").x == 2);
}

struct Watching {
    Watching(World &where, Peer &whose)
        : world(where)
        , peer(whose)
    {
    }
    bool until(const char *what, size_t times)
    {
        for (int i = 0; i < 200 && peer.count(what) < times; ++i) {
            world.loop.turn(2000000);
            peer.talk();
        }
        return peer.count(what) == times;
    }
    bool quiet(const char *what)
    {
        const size_t before = peer.count(what);
        for (int i = 0; i < 20; ++i) {
            world.loop.turn(2000000);
            peer.talk();
        }
        return peer.count(what) == before;
    }
    World &world;
    Peer &peer;
};

CASE("a stream shows a window by itself, only when it changes, and never without a free picture")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    const uint32_t camera = peer.capture();
    const uint32_t stream = peer.stream(camera, 1, newest(world), {}, 2);
    CHECK(watching.until("frame", 1));
    CHECK(peer.count("picture") == 1 && peer.last("picture").x == 200 && peer.last("picture").y == 120);
    CHECK(peer.last("frame").a == 1 && peer.last("frame").x == 100 && peer.last("frame").y == 60);
    CHECK((peer.around == Rect{0, 0, 100, 60}));
    CHECK((peer.seen(1, 100, 60) == std::array{255, 0, 0, 255}));
    CHECK(watching.quiet("frame"));

    Shown above(world, 400, 300, {0, 0, 1, 1});
    CHECK(watching.quiet("frame"));
    CHECK((peer.seen(1, 100, 60) == std::array{255, 0, 0, 255}));

    const auto paint = [&](Color color, float width = 100) {
        shown.peer.colored(shown.change, shown.root, width, 60, color);
        kdp::transaction::commit(shown.peer.channel, shown.change, 9);
        shown.peer.talk();
    };
    paint({0, 1, 0, 1});
    CHECK(watching.until("frame", 2));
    CHECK(peer.last("frame").a == 2 && (peer.seen(2, 199, 119) == std::array{0, 255, 0, 255}));
    CHECK((peer.seen(1, 100, 60) == std::array{255, 0, 0, 255}));
    paint({0, 0, 1, 1});
    CHECK(watching.until("frame", 3));
    CHECK(peer.last("frame").a == 3 && peer.count("picture") == 3);
    paint({1, 1, 0, 1});
    CHECK(watching.quiet("frame"));
    kdp::stream::release(peer.channel, stream, 1);
    peer.talk();
    CHECK(watching.until("frame", 4));
    CHECK(peer.last("frame").a == 1 && (peer.seen(1, 5, 5) == std::array{255, 255, 0, 255}));

    kdp::stream::release(peer.channel, stream, 2);
    kdp::stream::pause(peer.channel, stream, 1);
    peer.talk();
    paint({0, 1, 1, 1}, 120);
    CHECK(watching.quiet("frame"));
    kdp::stream::pause(peer.channel, stream, 0);
    peer.talk();
    CHECK(watching.until("frame", 5));
    CHECK(peer.count("forget") == 1 && peer.last("forget").a == 2);
    CHECK(peer.last("frame").a == 4 && peer.last("frame").x == 120 && peer.last("picture").x == 240);
    CHECK((peer.seen(4, 239, 119) == std::array{0, 255, 255, 255}));

    kdp::window::destroy(shown.peer.channel, shown.window);
    shown.peer.talk();
    CHECK(watching.until("ended", 1));
    CHECK(peer.count("error") == 0);
    kdp::stream::release(peer.channel, stream, 77);
    peer.talk();
    CHECK(peer.count("error") == 1);
}

CASE("a stream of a window has no outline, shadow or rounding of the engine, but the parts outside the window")
{
    World world;
    Ornament ornament;
    ornament.on = true;
    ornament.looks.resting = {12, 2, {0, 1, 0, 1}, 20, {0, 0, 0, 1}};
    ornament.looks.lit = ornament.looks.resting;
    world.engine.desktop().setOrnament(ornament);
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    const uint32_t ear = shown.peer.layer();
    kdp::transaction::set_parent(shown.peer.channel, shown.change, ear, shown.root);
    kdp::transaction::set_property(shown.peer.channel, shown.change, ear, 1, -10);
    kdp::transaction::set_property(shown.peer.channel, shown.change, ear, 2, 50);
    shown.peer.colored(shown.change, ear, 20, 30, {0, 0, 1, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 2);
    shown.peer.talk();
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    const uint32_t camera = peer.capture();
    peer.stream(camera, 1, newest(world), {});
    CHECK(watching.until("frame", 1));
    const uint32_t index = peer.last("frame").a;
    CHECK((peer.around == Rect{-10, 0, 110, 80}));
    CHECK((peer.seen(index, 10, 0) == std::array{255, 0, 0, 255}));
    CHECK((peer.seen(index, 109, 59) == std::array{255, 0, 0, 255}));
    CHECK((peer.seen(index, 5, 10) == std::array{0, 0, 0, 0}));
    CHECK((peer.seen(index, 5, 75) == std::array{0, 0, 255, 255}));
}

CASE("a window that ends between two pixels fills the whole picture of its stream")
{
    World world;
    Shown shown(world, 100, 56, {1, 0, 0, 1});
    const uint32_t lower = shown.peer.layer();
    kdp::transaction::set_parent(shown.peer.channel, shown.change, lower, shown.root);
    kdp::transaction::set_property(shown.peer.channel, shown.change, lower, 2, 28);
    shown.peer.colored(shown.change, lower, 100, 28, {0, 1, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 2);
    shown.peer.talk();
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    world.engine.desktop().setPlace(newest(world), {0, 13});
    peer.stream(peer.capture(), 1, newest(world), {}, 1.05f);
    CHECK(watching.until("frame", 1));
    const uint32_t index = peer.last("frame").a;
    CHECK(peer.last("picture").x == 105 && peer.last("picture").y == 59);
    CHECK((peer.around == Rect{0, 0, 100, 56}));
    CHECK((peer.seen(index, 50, 0) == std::array{255, 0, 0, 255}));
    CHECK((peer.seen(index, 50, 28) == std::array{255, 0, 0, 255}));
    const auto middle = peer.seen(index, 50, 29);
    CHECK(std::abs(middle[0] - 128) < 8 && std::abs(middle[1] - 128) < 8 && middle[3] == 255);
    CHECK((peer.seen(index, 50, 30) == std::array{0, 255, 0, 255}));
    CHECK((peer.seen(index, 104, 58) == std::array{0, 255, 0, 255}));
}

CASE("a stream of a part of the desktop follows the windows and stops while the screen is locked")
{
    World world;
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    const uint32_t camera = peer.capture();
    peer.stream(camera, 2, 0, {0, 0, 400, 300});
    CHECK(watching.until("frame", 1));
    CHECK((peer.seen(1, 200, 150) == std::array{0, 0, 0, 0}));
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    CHECK(watching.until("frame", 2));
    CHECK((peer.seen(peer.last("frame").a, 200, 150) == std::array{255, 0, 0, 255}));
    world.engine.desktop().beginLock();
    shown.peer.colored(shown.change, shown.root, 100, 60, {0, 1, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 9);
    shown.peer.talk();
    CHECK(watching.quiet("frame"));
}

CASE("a program is paced by the screen its window is on, and by any other while that one is off")
{
    World world;
    world.screen.plugBeside({400, 300, 60000});
    world.rest();
    Trusted trusted(world, 1);
    const uint32_t screens = trusted.peer.screens();
    trusted.peer.talk();
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    uint32_t serial = 10;
    const auto asks = [&](std::pair<bool, bool> wanted) {
        for (int i = 0; i < 100 && world.step(); ++i) { }
        CHECK(!world.screen.waiting());
        kdp::transaction::commit(shown.peer.channel, shown.change, ++serial);
        shown.peer.talk();
        world.settle();
        CHECK(world.screen.waitingEach() == wanted);
        world.step();
        shown.peer.talk();
        CHECK(shown.peer.last("presented").a == serial);
    };
    const WindowId window = newest(world);
    world.engine.desktop().setPlace(window, {50, 60});
    asks({true, false});
    world.engine.desktop().setPlace(window, {500, 60});
    asks({false, true});
    world.engine.desktop().setPlace(window, {330, 60});
    asks({true, false});
    world.engine.desktop().setPlace(window, {370, 60});
    asks({false, true});
    kdp::screens::set_power(trusted.peer.channel, screens, 2, 3);
    trusted.peer.talk();
    asks({true, false});
    kdp::screens::set_power(trusted.peer.channel, screens, 2, 0);
    trusted.peer.talk();
    asks({false, true});
}

CASE("pictures and streams of the desktop are empty where no screen is")
{
    World world;
    world.screen.plugBeside({200, 100, 60000});
    world.rest();
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    world.engine.desktop().setPlace(static_cast<WindowId>(newest(world)), {350, 60});
    world.rest();
    const uint32_t camera = peer.capture();
    const auto red = [](std::array<int, 4> pixel) { return pixel == std::array{255, 0, 0, 255}; };
    const auto clear = [](std::array<int, 4> pixel) { return pixel == std::array{0, 0, 0, 0}; };
    Watching watching{world, peer};
    peer.stream(camera, 2, 0, {300, 50, 200, 100});
    CHECK(watching.until("frame", 1));
    const uint32_t index = peer.last("frame").a;
    CHECK(red(peer.seen(index, 60, 20)) && red(peer.seen(index, 60, 65)) && red(peer.seen(index, 120, 20)));
    CHECK(clear(peer.seen(index, 120, 55)) && clear(peer.seen(index, 180, 90)));

    const auto taken = [&](float scale) {
        const auto width = static_cast<uint32_t>(200 * scale), height = static_cast<uint32_t>(100 * scale);
        kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
        CHECK(ftruncate(memory.get(), off_t{4} * width * height) == 0);
        fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
        kdp::capture::area(peer.channel, camera, 1, kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 0)), width, height, width * 4, 300, 50, scale, 0);
        peer.channel.flush();
        const auto pixel = [&](float x, float y) {
            std::array<uint8_t, 4> found{};
            const auto at = off_t{4} * (static_cast<uint32_t>(y * scale) * width + static_cast<uint32_t>(x * scale));
            CHECK(pread(memory.get(), found.data(), 4, at) == 4);
            return std::array<int, 4>{found[0], found[1], found[2], found[3]};
        };
        for (int i = 0; i < 200 && !pixel(60, 20)[3]; ++i) {
            world.loop.turn(5);
        }
        CHECK(pixel(60, 20)[3] == 255 && pixel(60, 65) == pixel(60, 20) && pixel(120, 49) == pixel(60, 20));
        CHECK(clear(pixel(120, 51)) && clear(pixel(180, 90)));
    };
    taken(1);
    taken(2);
    CHECK(peer.count("error") == 0);
}

CASE("a stream can show only the content of a window, and the cursor while it is over it")
{
    World world;
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    const uint32_t desk = peer.desk();
    kdp::desk::offer_frames(peer.channel, desk, 0, 20, 0, 0, 8, 20);
    peer.talk();
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    const uint32_t seat = shown.peer.seat();
    kdp::window::set_framed(shown.peer.channel, shown.window, 1);
    shown.peer.talk();
    const uint32_t bar = peer.layer();
    const uint32_t change = peer.transaction();
    peer.colored(change, bar, 100, 20, {0, 1, 0, 1});
    kdp::transaction::commit(peer.channel, change, 1);
    kdp::desk::set_frame(peer.channel, desk, newest(world), bar);
    peer.talk();
    shown.peer.answer(shown.window);
    shown.peer.colored(shown.change, shown.root, 100, 60, {1, 0, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 2);
    shown.peer.talk();
    world.step();

    const uint32_t camera = peer.capture();
    peer.stream(camera, 1, newest(world), {});
    CHECK(watching.until("frame", 1));
    CHECK((peer.around == Rect{0, 0, 100, 80}));
    const uint32_t stream = peer.stream(camera, 1, newest(world), {}, 0, 1 | 4);
    CHECK(watching.until("frame", 2));
    CHECK((peer.around == Rect{0, 20, 100, 60}));
    CHECK(peer.last("picture").x == 100 && peer.last("picture").y == 60);
    CHECK((peer.seen(peer.last("frame").a, 50, 0) == std::array{255, 0, 0, 255}));

    const auto place = *world.engine.desktop().place(newest(world));
    const auto redAt = [&](int x, int y) {
        return peer.seen(peer.last("frame").a, static_cast<uint32_t>(x), static_cast<uint32_t>(y)) == std::array{255, 0, 0, 255};
    };
    const auto pointed = [&](float x, float y, size_t frames) {
        kdp::stream::release(peer.channel, stream, peer.last("frame").a);
        world.screen.input().pointerPlaced(world.now, (place.x + x) / 400, (place.y + y) / 300);
        shown.peer.talk();
        kdp::seat::set_cursor_shape(shown.peer.channel, seat, shown.peer.last("enter").a, 1);
        shown.peer.talk();
        return watching.until("frame", frames);
    };
    CHECK(pointed(30, 20, 3));
    CHECK(!redAt(31, 24) && redAt(80, 50));
    CHECK(pointed(-50, 20, 4));
    CHECK(redAt(31, 24));
}

CASE("a stream can have all its pictures at once and show a picture again")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    Watching watching{world, peer};
    const uint32_t stream = peer.stream(peer.capture(), 1, newest(world), {}, 1, 4 | 8);
    CHECK(watching.until("frame", 1));
    CHECK(peer.count("picture") == 3 && peer.last("frame").a == 1);
    CHECK(watching.quiet("frame"));
    kdp::stream::refresh(peer.channel, stream);
    peer.talk();
    CHECK(watching.until("frame", 2));
    CHECK(peer.last("frame").a == 2 && peer.count("picture") == 3);
    CHECK((peer.seen(2, 50, 30) == std::array{255, 0, 0, 255}));

    shown.peer.colored(shown.change, shown.root, 120, 60, {0, 1, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 9);
    shown.peer.talk();
    CHECK(watching.until("frame", 3));
    CHECK(peer.count("forget") == 3 && peer.count("picture") == 6 && peer.last("picture").x == 120);
    CHECK(peer.last("frame").a == 4 && (peer.seen(4, 119, 59) == std::array{0, 255, 0, 255}));
    kdp::stream::release(peer.channel, stream, 1);
    kdp::stream::release(peer.channel, stream, 2);
    kdp::stream::release(peer.channel, stream, 4);
    peer.talk();
    CHECK(peer.count("error") == 0);
    kdp::stream::release(peer.channel, stream, 5);
    peer.talk();
    CHECK(peer.count("error") == 1);
}

CASE("the desk holds the keys while the window under it stays the active one")
{
    World world;
    Shown first(world, 100, 60, {1, 0, 0, 1});
    first.peer.seat();
    Shown second(world, 100, 60, {0, 1, 0, 1});
    second.peer.seat();
    first.peer.talk();
    second.peer.talk();
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    peer.seat();
    const uint32_t shortcuts[][4]{{1, 'K', 0, 10}};
    kdp::desk::set_shortcuts(peer.channel, desk, std::as_bytes(std::span(shortcuts)));
    peer.talk();
    const auto keys = [](const Peer &heard) {
        return heard.count("key down") + heard.count("key up");
    };
    const auto tap = [&](uint32_t code) {
        world.screen.input().keyChanged(world.now, code, true);
        world.screen.input().keyChanged(world.now, code, false);
        first.peer.talk();
        second.peer.talk();
        peer.talk();
    };
    tap(KEY_A);
    CHECK(keys(second.peer) == 2);
    const size_t blurs = second.peer.count("blur");
    const size_t configures = second.peer.count("configure");

    kdp::desk::hold_keys(peer.channel, desk, 1);
    peer.talk();
    second.peer.talk();
    CHECK(second.peer.count("blur") == blurs + 1 && second.peer.count("configure") == configures);
    CHECK(peer.count("focus") == 1 && peer.last("focus").b == 0);
    tap(KEY_A);
    CHECK(keys(second.peer) == 2 && keys(peer) == 2);
    tap(KEY_K);
    CHECK(peer.count("shortcut") == 2 && keys(peer) == 2);
    kdp::desk::activate(peer.channel, desk, newest(world) - 1);
    peer.talk();
    tap(KEY_B);
    CHECK(keys(first.peer) == 0 && keys(peer) == 4);

    kdp::desk::hold_keys(peer.channel, desk, 2);
    peer.talk();
    tap(KEY_K);
    CHECK(peer.count("shortcut") == 2 && keys(peer) == 6);
    const size_t focuses = first.peer.count("focus");
    kdp::desk::hold_keys(peer.channel, desk, 0);
    peer.talk();
    first.peer.talk();
    CHECK(peer.count("blur") == 1 && first.peer.count("focus") == focuses + 1);
    tap(KEY_A);
    CHECK(keys(first.peer) == 2 && keys(peer) == 6);

    kdp::desk::hold_keys(peer.channel, desk, 2);
    peer.talk();
    world.engine.desktop().beginLock();
    tap(KEY_A);
    CHECK(keys(peer) == 6 && peer.count("blur") == 2);
    kdp::desk::hold_keys(peer.channel, desk, 2);
    peer.talk();
    CHECK(peer.count("blur") == 3 && peer.count("focus") == 2);
}

CASE("the desk can hold the pointer, and windows neither lose it nor hear from it")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    shown.peer.seat();
    shown.peer.talk();
    auto &input = world.screen.input();
    const auto at = [&](float x, float y) {
        input.pointerPlaced(world.now, x / 400, y / 300);
        shown.peer.talk();
    };
    const auto click = [&] {
        input.pointerButton(world.now, BTN_LEFT, true);
        input.pointerButton(world.now, BTN_LEFT, false);
        shown.peer.talk();
    };
    const auto place = *world.engine.desktop().place(newest(world));
    at(place.x + 10, place.y + 10);
    CHECK(shown.peer.count("enter") == 1);
    const size_t moves = shown.peer.count("motion");
    const size_t clicks = shown.peer.count("press");
    const size_t turns = shown.peer.count("axis");
    {
        Trusted shell(world, 1);
        Peer &peer = shell.peer;
        const uint32_t desk = peer.desk();
        kdp::desk::hold_pointer(peer.channel, desk, 1);
        peer.talk();
        at(place.x + 20, place.y + 20);
        click();
        input.pointerAxis(world.now, false, 15, 120, AxisSource::Wheel);
        peer.talk();
        shown.peer.talk();
        CHECK(shown.peer.count("leave") == 0 && shown.peer.count("motion") == moves && shown.peer.count("press") == clicks && shown.peer.count("axis") == turns);
        CHECK(peer.count("pressed") == 1 && peer.last("pressed").a == BTN_LEFT);
        CHECK(peer.count("turned") == 1 && peer.last("turned").a == 15 && peer.last("turned").b == 120);

        kdp::desk::hold_pointer(peer.channel, desk, 0);
        peer.talk();
        at(place.x + 30, place.y + 30);
        click();
        CHECK(shown.peer.count("motion") == moves + 1 && shown.peer.count("press") == clicks + 1 && peer.count("pressed") == 1);
        kdp::desk::hold_pointer(peer.channel, desk, 1);
        peer.talk();
    }
    world.settle();
    click();
    CHECK(shown.peer.count("press") == clicks + 2);
}

CASE("the desk can have a window picked, and nothing else hears of it")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    shown.peer.seat();
    shown.peer.talk();
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    const uint32_t shortcuts[][4]{{1, 'K', 0, 10}};
    kdp::desk::set_shortcuts(peer.channel, desk, std::as_bytes(std::span(shortcuts)));
    auto &input = world.screen.input();
    const auto hear = [&] {
        peer.talk();
        shown.peer.talk();
        peer.talk();
    };
    const auto at = [&](float x, float y) {
        input.pointerPlaced(world.now, x / 400, y / 300);
        hear();
    };
    const auto button = [&](uint32_t which, bool down) {
        input.pointerButton(world.now, which, down);
        hear();
    };
    const auto key = [&](uint32_t code, bool down) {
        input.keyChanged(world.now, code, down);
        hear();
    };
    const auto ask = [&] {
        kdp::desk::pick_window(peer.channel, desk, 8);
        hear();
    };
    const auto place = *world.engine.desktop().place(newest(world));
    at(place.x + 10, place.y + 10);
    CHECK(shown.peer.count("enter") == 1);
    const size_t moves = shown.peer.count("motion");

    ask();
    CHECK(shown.peer.count("leave") == 1 && peer.count("picked") == 0 && peer.count("pointed") == 0);
    input.pointerPlaced(world.now, (place.x + 15) / 400, (place.y + 15) / 300);
    input.pointerPlaced(world.now, (place.x + 20) / 400, (place.y + 20) / 300);
    world.step();
    hear();
    CHECK(peer.count("pointed") == 1);
    NEAR(peer.last("pointed").x, place.x + 20, 0.01);
    NEAR(peer.last("pointed").y, place.y + 20, 0.01);
    button(BTN_LEFT, true);
    button(BTN_RIGHT, true);
    button(BTN_LEFT, false);
    CHECK(peer.count("picked") == 0);
    button(BTN_RIGHT, false);
    CHECK(peer.count("picked") == 1 && peer.last("picked").a == 0 && peer.last("picked").x == -1 && peer.last("picked").y == -1);
    ask();
    button(BTN_LEFT, true);
    button(BTN_LEFT, false);
    CHECK(peer.count("picked") == 2 && peer.last("picked").a == newest(world));
    NEAR(peer.last("picked").x, place.x + 20, 0.01);
    CHECK(shown.peer.count("press") == 0 && shown.peer.count("motion") == moves && shown.peer.count("enter") == 3);

    ask();
    key(KEY_K, true);
    key(KEY_K, false);
    CHECK(peer.count("shortcut") == 0);
    const Point before = world.engine.desktop().pointer();
    key(KEY_RIGHT, true);
    key(KEY_RIGHT, false);
    NEAR(world.engine.desktop().pointer().x, before.x + 10, 0.01);
    key(KEY_ENTER, true);
    CHECK(peer.count("picked") == 3 && peer.last("picked").a == newest(world));
    key(KEY_ENTER, false);
    CHECK(shown.peer.count("key down") == 0 && shown.peer.count("key up") == 0);
    ask();
    key(KEY_ESC, true);
    key(KEY_ESC, false);
    CHECK(peer.count("picked") == 4 && peer.last("picked").a == 0 && peer.last("picked").x == -1);
    key(KEY_K, true);
    key(KEY_K, false);
    CHECK(peer.count("shortcut") == 2);
    key(KEY_A, true);
    ask();
    key(KEY_A, false);
    CHECK(shown.peer.count("key down") == 1 && shown.peer.count("key up") == 1);

    at(395, 295);
    button(BTN_LEFT, true);
    button(BTN_LEFT, false);
    CHECK(peer.count("picked") == 5 && peer.last("picked").a == 0);
    NEAR(peer.last("picked").x, 395, 0.01);
    ask();
    input.touchDown(world.now, 3, (place.x + 5) / 400, (place.y + 5) / 300);
    input.touchMoved(world.now, 3, (place.x + 9) / 400, (place.y + 5) / 300);
    input.touchUp(world.now, 3);
    hear();
    CHECK(peer.count("picked") == 6 && peer.last("picked").a == newest(world) && shown.peer.count("touch") == 0);
    NEAR(peer.last("picked").x, place.x + 9, 0.01);

    ask();
    world.engine.desktop().beginLock();
    hear();
    CHECK(peer.count("picked") == 7 && peer.last("picked").a == 0);
    ask();
    CHECK(peer.count("picked") == 8 && peer.last("picked").a == 0 && peer.last("picked").x == -1);
}

CASE("a desk that dies while a window is picked gives the pointer back")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    shown.peer.seat();
    shown.peer.talk();
    const auto place = *world.engine.desktop().place(newest(world));
    world.screen.input().pointerPlaced(world.now, (place.x + 10) / 400, (place.y + 10) / 300);
    {
        Trusted shell(world, 1);
        kdp::desk::pick_window(shell.peer.channel, shell.peer.desk(), 35);
        shell.peer.talk();
        shown.peer.talk();
        CHECK(shown.peer.count("leave") == 1);
    }
    world.settle();
    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    shown.peer.talk();
    CHECK(shown.peer.count("enter") == 2 && shown.peer.count("press") == 1);
}

CASE("the desk puts a window where it wants it, once the window has its size")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    const uint32_t window = newest(world);
    const auto place = [&] {
        return *world.engine.desktop().place(window);
    };
    const auto put = [&](Rect at) {
        kdp::desk::set_rect(peer.channel, desk, window, at.x, at.y, at.width, at.height);
        peer.talk();
        shown.peer.talk();
    };
    const size_t before = shown.peer.count("configure");
    put({30, 40, 100, 60});
    CHECK(shown.peer.count("configure") == before);
    CHECK(place().x == 30 && place().y == 40 && place().width == 100);

    put({50, 60, 140, 80});
    CHECK(shown.peer.count("configure") == before + 1 && shown.peer.last("configure").x == 140 && shown.peer.last("configure").y == 80);
    CHECK(place().x == 30 && place().width == 100);
    shown.peer.answer(shown.window);
    shown.peer.colored(shown.change, shown.root, 140, 80, {1, 0, 0, 1});
    kdp::transaction::commit(shown.peer.channel, shown.change, 2);
    shown.peer.talk();
    CHECK(place().x == 50 && place().y == 60 && place().width == 140 && place().height == 80);

    kdp::desk::set_state(peer.channel, desk, window, Maximised, 1);
    peer.talk();
    shown.peer.talk();
    const size_t large = shown.peer.count("configure");
    put({10, 10, 100, 60});
    CHECK(shown.peer.count("configure") == large + 1 && shown.peer.last("configure").x == 100 && shown.peer.last("configure").y == 60);
    CHECK(shown.peer.last("configure").b & Maximised);
    put({10, 10, 0, 60});
    CHECK(shown.peer.count("configure") == large + 1 && peer.count("error") == 1);
}

CASE("the desk places no window that is not there")
{
    World world;
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    kdp::desk::set_rect(peer.channel, desk, 987654, 0, 0, 10, 10);
    peer.talk();
    CHECK(peer.count("error") == 0);
}

CASE("only the bridge names processes, and only the desk has windows killed")
{
    World world;
    Trusted bridge(world, 2);
    Peer &owner = bridge.peer;
    const uint32_t root = owner.layer();
    const uint32_t window = owner.window(root);
    const uint32_t change = owner.transaction();
    kdp::window::set_process(owner.channel, window, 4321);
    owner.talk();
    owner.answer(window);
    owner.colored(change, root, 100, 60, {1, 0, 0, 1});
    kdp::transaction::commit(owner.channel, change, 1);
    owner.talk();
    world.step();
    Trusted shell(world, 1);
    const uint32_t desk = shell.peer.desk();
    kdp::desk::kill(shell.peer.channel, desk, newest(world));
    shell.peer.talk();
    owner.talk();
    CHECK(owner.count("kill") == 1 && owner.count("error") == 0 && shell.peer.count("error") == 0);
    CHECK(shell.peer.processes.at(newest(world)) == 4321);
    kdp::desk::kill(shell.peer.channel, desk, 987654);
    shell.peer.talk();
    CHECK(shell.peer.count("error") == 0);

    Shown plain(world);
    kdp::window::set_process(plain.peer.channel, plain.window, 1);
    plain.peer.talk();
    CHECK(plain.peer.count("error") == 1);
}

CASE("a desk that asks for it hears where the pointer is, once for all that came together")
{
    World world;
    Trusted shell(world);
    Trusted another(world);
    const uint32_t desk = shell.peer.desk();
    another.peer.desk();
    auto &desktop = world.engine.desktop();
    desktop.pointerPlaced(world.now, 0.5f, 0.5f);
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("pointer at") == 0);
    kdp::desk::follow_pointer(shell.peer.channel, desk, 1);
    shell.peer.talk();
    CHECK(shell.peer.count("pointer at") == 1);
    const Point first = desktop.pointer();
    CHECK(shell.peer.last("pointer at").x == first.x && shell.peer.last("pointer at").y == first.y);
    for (int i = 0; i < 5; ++i) {
        desktop.pointerMoved(world.now, -3, 2);
    }
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("pointer at") == 2);
    CHECK(shell.peer.last("pointer at").x == first.x - 15 && shell.peer.last("pointer at").y == first.y + 10);
    world.step();
    kdp::desk::follow_pointer(shell.peer.channel, desk, 1);
    shell.peer.talk();
    CHECK(shell.peer.count("pointer at") == 2);
    kdp::desk::follow_pointer(shell.peer.channel, desk, 0);
    shell.peer.talk();
    desktop.pointerMoved(world.now, 7, 7);
    world.step();
    shell.peer.talk();
    another.peer.talk();
    CHECK(shell.peer.count("pointer at") == 2 && shell.peer.open);
    CHECK(another.peer.count("pointer at") == 0);
    kdp::desk::follow_pointer(shell.peer.channel, desk, 2);
    shell.peer.talk();
    CHECK(shell.peer.last("error").a == 5);
}

CASE("the desk hears which screen is the active one and chooses another")
{
    World world;
    Trusted shell(world);
    const uint32_t desk = shell.peer.desk();
    shell.peer.talk();
    const uint32_t first = world.engine.desktop().screens().begin()->first;
    CHECK(shell.peer.count("active screen") == 1 && shell.peer.last("active screen").a == first);
    kengine::Screen beside = world.engine.desktop().screens().begin()->second;
    beside.name = first + 1;
    beside.area.x = beside.area.right();
    world.engine.desktop().addScreen(beside);
    for (const auto &[command, active] : {std::pair{64u + 33, first + 1}, std::pair{64u + 9, first}, std::pair{64u + 5, first + 1}}) {
        kdp::desk::shortcut_window_command(shell.peer.channel, desk, 0, command);
        shell.peer.talk();
        CHECK(shell.peer.last("active screen").a == active);
    }
    CHECK(shell.peer.count("active screen") == 4 && shell.peer.open);
    for (const uint32_t command : {0u, 13u, 31u, 40u, 64u, 65u, 64u + 7, 64u + 13, 64u + 40, 128u, ~0u}) {
        Trusted wrong(world);
        kdp::desk::shortcut_window_command(wrong.peer.channel, wrong.peer.desk(), 0, command);
        wrong.peer.talk();
        CHECK(wrong.peer.last("error").a == 5);
    }
}

CASE("the desk hides a window from the task bar and the switcher")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    peer.talk();
    const uint32_t window = newest(world);
    const uint32_t usual = peer.hints.at(window);
    CHECK((usual & 3) == 0);
    const auto skip = [&](uint32_t bar, uint32_t switcher) {
        kdp::desk::set_skipping(peer.channel, desk, window, bar, switcher);
        peer.talk();
        world.step();
        peer.talk();
    };
    skip(1, 0);
    CHECK(peer.hints.at(window) == (usual | NotInTaskBar));
    skip(0, 1);
    CHECK(peer.hints.at(window) == (usual | NotInSwitcher));
    skip(0, 0);
    CHECK(peer.hints.at(window) == usual);
}

CASE("a program and a desk make a window see through, and the other desks hear of it")
{
    World world;
    Shown shown(world, 100, 60, {1, 1, 1, 1});
    const uint32_t window = newest(world);
    const auto place = *world.engine.desktop().place(window);
    const int x = static_cast<int>(place.x) + 20;
    const int y = static_cast<int>(place.y) + 20;
    Trusted first(world, 1);
    Trusted second(world, 1);
    const uint32_t desk = first.peer.desk();
    second.peer.desk();
    const auto settled = [&] {
        for (Peer *peer : {&shown.peer, &first.peer, &second.peer}) {
            peer->talk();
        }
        world.rest();
        for (Peer *peer : {&shown.peer, &first.peer, &second.peer}) {
            peer->talk();
        }
    };
    settled();
    CHECK(is(world, x, y, {255, 255, 255}) && first.peer.count("opacity") == 0);

    kdp::desk::set_opacity(first.peer.channel, desk, window, 0.2f);
    settled();
    CHECK(is(world, x, y, {51, 51, 51}));
    CHECK(first.peer.count("opacity") == 0 && second.peer.count("opacity") == 1 && second.peer.last("opacity").a == window);
    NEAR(second.peer.last("opacity").x, 0.2, 0.001);

    kdp::window::set_opacity(shown.peer.channel, shown.window, 0.6f);
    settled();
    CHECK(is(world, x, y, {153, 153, 153}));
    CHECK(first.peer.count("opacity") == 1 && second.peer.count("opacity") == 2);
    Trusted late(world, 1);
    late.peer.desk();
    late.peer.talk();
    world.step();
    late.peer.talk();
    CHECK(late.peer.count("opacity") == 1);
    kdp::window::set_opacity(shown.peer.channel, shown.window, 1);
    settled();
    CHECK(is(world, x, y, {255, 255, 255}));
    CHECK(shown.peer.count("error") == 0 && first.peer.count("error") == 0);
    kdp::window::set_opacity(shown.peer.channel, shown.window, 1.5f);
    settled();
    CHECK(shown.peer.count("error") == 1);
}

CASE("a program's colours reach the desk when a window opens and whenever they change")
{
    World world;
    Peer owner(world);
    Trusted shell(world, 1);
    const uint32_t desk = shell.peer.desk();
    shell.peer.talk();
    const uint32_t root = owner.layer();
    const uint32_t window = owner.window(root);
    const uint32_t change = owner.transaction();
    kdp::window::set_colours(owner.channel, window, "BreezeDark");
    owner.talk();
    owner.answer(window);
    owner.colored(change, root, 100, 60, {1, 0, 0, 1});
    kdp::transaction::commit(owner.channel, change, 1);
    owner.talk();
    world.step();
    shell.peer.talk();
    kdp::desk::set_blurring(shell.peer.channel, desk, 0);
    shell.peer.talk();
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("colours") == 1 && shell.peer.last("colours").a == newest(world) && shell.peer.last("colours").text == "BreezeDark");
    kdp::window::set_colours(owner.channel, window, "BreezeLight");
    owner.talk();
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("colours") == 2 && shell.peer.last("colours").text == "BreezeLight");
    kdp::window::set_colours(owner.channel, window, "BreezeLight");
    owner.talk();
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("colours") == 2);
    kdp::window::set_colours(owner.channel, window, "");
    owner.talk();
    world.step();
    shell.peer.talk();
    CHECK(shell.peer.count("colours") == 3 && shell.peer.last("colours").text.empty());
    CHECK(owner.count("error") == 0);
}

CASE("a program's request for the window menu reaches the desk with the window and the point")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    shown.peer.seat();
    shown.peer.talk();
    Trusted shell(world, 1);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    kdp::desk::set_blurring(peer.channel, desk, 0);
    peer.talk();
    world.step();
    peer.talk();
    const kengine::WindowId window = newest(world);
    const kengine::Rect place = *world.engine.desktop().place(window);
    kdp::window::show_menu(shown.peer.channel, shown.window, 15, 25);
    shown.peer.talk();
    world.step();
    peer.talk();
    CHECK(peer.count("menu_wanted") == 1 && peer.last("menu_wanted").a == window);
    NEAR(peer.last("menu_wanted").x, place.x + 15, 0.01);
    NEAR(peer.last("menu_wanted").y, place.y + 25, 0.01);
    kdp::window::show_menu(shown.peer.channel, shown.window, 16385, 0);
    shown.peer.talk();
    world.step();
    shown.peer.talk();
    CHECK(!shown.peer.open);
    CHECK(shown.peer.count("error") == 1 && shown.peer.last("error").a == 5);
    CHECK(shown.peer.reason == "bad place");
    peer.talk();
    CHECK(peer.count("menu_wanted") == 1);
}

CASE("only the shell hears which window wants its menu")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    Trusted shell(world, 1);
    Trusted bridge(world, 2);
    shell.peer.desk();
    bridge.peer.desk();
    shell.peer.talk();
    bridge.peer.talk();
    kdp::window::show_menu(shown.peer.channel, shown.window, 15, 25);
    shown.peer.talk();
    world.step();
    shell.peer.talk();
    bridge.peer.talk();
    CHECK(shell.peer.count("menu_wanted") == 1);
    CHECK(bridge.peer.open && bridge.peer.count("menu_wanted") == 0);
}

CASE("workspace swipes report direction and progress")
{
    World world;
    Trusted shell(world, 1);
    shell.peer.seat();
    shell.peer.desk();
    shell.peer.talk();
    auto &input = static_cast<SeatActivity &>(world.engine);

    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Begin, 3});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Update, 3, {-100, 2}});
    shell.peer.talk();
    CHECK(shell.peer.count("workspace swipe") == 2);
    auto event = shell.peer.last("workspace swipe");
    CHECK(event.a == 2 && event.b == 3 && event.x == 0.5f && event.y == 1);
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Update, 3, {-110, 0}});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::End, 3});
    shell.peer.talk();
    CHECK(shell.peer.count("workspace swipe") == 4);
    event = shell.peer.last("workspace swipe");
    CHECK(event.a == 3 && event.b == 3 && event.x == 1 && event.y == 1);

    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Begin, 3});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Update, 3, {5, -50}});
    world.engine.desktop().beginLock();
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::End, 3});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Begin, 3});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Update, 3, {0, -150}});
    input.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::End, 3});
    shell.peer.talk();
    CHECK(shell.peer.count("workspace swipe") == 7);
    event = shell.peer.last("workspace swipe");
    CHECK(event.a == 4 && event.b == 3 && event.x == 0.25f && event.y == 3);
}

CASE("the desk can filter, turn and magnify the picture, and pictures of the screen show it")
{
    World world;
    Shown shown(world, 100, 60, {1, 1, 1, 1});
    const auto place = *world.engine.desktop().place(newest(world));
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t desk = peer.desk();
    const auto settled = [&] {
        peer.talk();
        for (int i = 0; i < 60 && world.step(); ++i) {
        }
    };
    world.screen.input().pointerPlaced(world.now, 0, 0);
    settled();
    CHECK(is(world, x + 20, y + 20, {255, 255, 255}));

    kdp::desk::set_tone(peer.channel, desk, {}, 1);
    settled();
    CHECK(is(world, x + 20, y + 20, {0, 0, 0}));
    kdp::desk::turn_window(peer.channel, desk, static_cast<uint32_t>(newest(world)), 1);
    settled();
    CHECK(is(world, x + 20, y + 20, {255, 255, 255}));
    const std::array<float, 9> filter{0, 0, 0, 0, 1, 0, 0, 0, 0};
    kdp::desk::turn_window(peer.channel, desk, static_cast<uint32_t>(newest(world)), 0);
    kdp::desk::set_tone(peer.channel, desk, std::as_bytes(std::span(filter)), 0);
    settled();
    CHECK(is(world, x + 20, y + 20, {0, 255, 0}));

    kdp::desk::set_tone(peer.channel, desk, {}, 0);
    world.screen.input().pointerPlaced(world.now, float(x) / 400, float(y) / 300);
    settled();
    CHECK(is(world, x + 110, y + 20, {0, 0, 0}));
    kdp::desk::magnify(peer.channel, desk, 1.2f, 100, 0, 2, 15);
    settled();
    CHECK(is(world, x + 110, y + 20, {255, 255, 255}));
    CHECK(is(world, x + 125, y + 20, {0, 0, 0}));

    const size_t bytes = 8 * 8 * 4;
    kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    CHECK(ftruncate(memory.get(), static_cast<off_t>(bytes)) == 0);
    fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    kdp::capture::area(peer.channel, peer.capture(), 1, kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 0)), 8, 8, 32, place.x + 106, place.y + 16, 1, 0);
    peer.channel.flush();
    std::array<uint8_t, 4> taken{};
    for (int i = 0; i < 200 && taken[3] == 0; ++i) {
        world.loop.turn(5);
        CHECK(pread(memory.get(), taken.data(), 4, 4 * (8 * 4 + 4)) == 4);
    }
    CHECK(taken[0] == 255 && taken[1] == 255 && taken[2] == 255);

    kdp::desk::magnify(peer.channel, desk, 1, 0, 0, 0, 15);
    settled();
    CHECK(is(world, x + 110, y + 20, {0, 0, 0}));
    CHECK(peer.count("error") == 0);
}

CASE("a shaken cursor grows and rests, but not while a button is held")
{
    World world;
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t desk = peer.desk();
    auto &input = world.screen.input();
    const auto shake = [&] {
        for (int turn = 0; turn < 12; ++turn) {
            world.now += 20000000;
            input.pointerMoved(world.now, turn % 2 ? -150.0f : 150.0f, 0);
        }
    };
    const auto pass = [&](Nanoseconds time) {
        world.now += time;
        world.step();
        world.step();
    };
    const auto cursor = [&] {
        const auto frame = world.engine.desktop().scene().frame({{0, 0, 400, 300}, 1}, world.now);
        for (const auto &item : frame.items) {
            if (item.layer >> 32 == 0 && item.buffer) {
                return item.rect;
            }
        }
        return Rect{};
    };
    input.pointerPlaced(world.now, 0.2f, 0.5f);
    pass(0);
    const Rect usual = cursor();
    CHECK(usual.width > 4);
    shake();
    pass(300000000);
    NEAR(world.engine.desktop().cursorGrowth(), 1, 0);

    kdp::desk::watch_shakes(peer.channel, desk, 1, 1000, 4, 3, 0);
    peer.talk();
    input.pointerButton(world.now, 0x110, true);
    shake();
    pass(300000000);
    NEAR(world.engine.desktop().cursorGrowth(), 1, 0);
    input.pointerButton(world.now, 0x110, false);
    shake();
    pass(300000000);
    NEAR(world.engine.desktop().cursorGrowth(), 3, 0);
    NEAR(cursor().width, usual.width * 3, 1.5);
    const Point at = world.engine.desktop().pointer();
    CHECK(cursor().x <= at.x && cursor().right() > at.x);
    pass(2000000000);
    pass(300000000);
    NEAR(world.engine.desktop().cursorGrowth(), 1, 0);
    NEAR(cursor().width, usual.width, 0);
    shake();
    pass(100000000);
    kdp::desk::watch_shakes(peer.channel, desk, 0, 0, 4, 3, 0);
    peer.talk();
    pass(300000000);
    NEAR(world.engine.desktop().cursorGrowth(), 1, 0);
    CHECK(peer.count("error") == 0);
}

CASE("bad filters and magnifications are refused")
{
    const auto refused = [](auto ask) {
        World world;
        Trusted trusted(world);
        ask(trusted.peer.channel, trusted.peer.desk());
        trusted.peer.talk();
        return trusted.peer.count("error") == 1 && trusted.peer.last("error").a == 5;
    };
    std::array<float, 9> filter{1, 0, 0, 0, 1, 0, 0, 0, 1};
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_tone(channel, desk, std::as_bytes(std::span(filter)).first(32), 0); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_tone(channel, desk, {}, 2); }));
    filter[4] = std::numeric_limits<float>::quiet_NaN();
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_tone(channel, desk, std::as_bytes(std::span(filter)), 0); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::turn_window(channel, desk, 1, 2); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::magnify(channel, desk, 0.5f, 0, 0, 0, 15); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::watch_shakes(channel, desk, 2, 1000, 4, 3, 1); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::watch_shakes(channel, desk, 1, 60001, 4, 3, 1); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::watch_shakes(channel, desk, 1, 1000, 0, 3, 1); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::watch_shakes(channel, desk, 1, 1000, 4, 100, 1); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::watch_shakes(channel, desk, 1, 1000, 4, 3, -1); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_rect(channel, desk, 1, 0, 0, 0, 10); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_rect(channel, desk, 1, 2e6f, 0, 10, 10); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_skipping(channel, desk, 1, 2, 0); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_opacity(channel, desk, 1, -0.1f); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::set_opacity(channel, desk, 1, 1.1f); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::pick_window(channel, desk, 0); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::pick_window(channel, desk, 36); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::magnify(channel, desk, 1e9f, 0, 0, 0, 15); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::magnify(channel, desk, 2, 0, 4, 0, 15); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::magnify(channel, desk, 2, 0, 0, 3, 15); }));
    CHECK(refused([&](kdp::Channel &channel, uint32_t desk) { kdp::desk::pan(channel, desk, 100, 0); }));
}

CASE("the shell divides a screen into tiles, puts windows into them and hears when one is pulled")
{
    struct Record {
        uint32_t id;
        float area[4];
        float gaps[4];
        uint32_t pulls, anchors;
    };
    std::vector<Record> tiles{{11, {0, 0, 100, 300}, {4, 4, 2, 4}, 4, 1}, {12, {100, 0, 300, 300}, {2, 4, 4, 4}, 1, 0}};
    World world(severalModes);
    Trusted bridge(world, 2);
    Peer &peer = bridge.peer;
    const uint32_t root = peer.layer();
    const uint32_t own = peer.window(root);
    const uint32_t change = peer.transaction();
    kdp::window::set_manner(peer.channel, own, 0, 8);
    peer.talk();
    peer.answer(own);
    peer.colored(change, root, 100, 60, {1, 0, 0, 1});
    kdp::transaction::commit(peer.channel, change, 1);
    peer.talk();
    world.step();
    Trusted shell(world, 1);
    const uint32_t desk = shell.peer.desk();
    shell.peer.talk();
    const uint32_t window = newest(world);
    const uint32_t output = shell.peer.last("output").a;
    CHECK(shell.peer.codes[output] == screenCode("DP-3", "Model", std::nullopt));
    CHECK(shell.peer.count("tile") == 0);
    kdp::desk::set_tiles(shell.peer.channel, desk, output, std::as_bytes(std::span(tiles)));
    kdp::desk::put_in_tile(shell.peer.channel, desk, window, 12);
    const auto turn = [&] {
        shell.peer.talk();
        peer.talk();
        world.step();
        peer.talk();
        shell.peer.talk();
    };
    turn();
    CHECK(shell.peer.count("tile") == 1 && shell.peer.last("tile").a == window && shell.peer.last("tile").b == 12);
    CHECK((shell.peer.last("states").b & (131072 | 3840)) == 131072);
    CHECK(peer.last("configure").x == 294 && peer.last("configure").y == 292);
    kdp::desk::put_in_tile(shell.peer.channel, desk, window, 11);
    turn();
    CHECK(shell.peer.last("tile").b == 11 && (shell.peer.last("states").b & (131072 | 3840)) == (131072 | 256));
    kdp::desk::set_tiles(shell.peer.channel, desk, output, {});
    turn();
    CHECK(shell.peer.last("tile").b == 0 && !(shell.peer.last("states").b & (131072 | 3840)));
    CHECK(shell.peer.count("error") == 0 && peer.count("error") == 0);

    const auto refused = [&](auto spoil, size_t left = 0) {
        World other;
        Trusted trusted(other);
        auto bad = tiles;
        spoil(bad);
        const auto bytes = std::as_bytes(std::span(bad));
        kdp::desk::set_tiles(trusted.peer.channel, trusted.peer.desk(), trusted.peer.last("output").a, bytes.first(bytes.size() - left));
        trusted.peer.talk();
        return trusted.peer.count("error") == 1 && trusted.peer.last("error").a == 5;
    };
    CHECK(!refused([](auto &) {}));
    CHECK(refused([](auto &) {}, 4));
    CHECK(refused([](auto &bad) { bad[0].id = 0; }));
    CHECK(refused([](auto &bad) { bad[0].id = 12; }));
    CHECK(refused([](auto &bad) { bad[1].area[0] = std::numeric_limits<float>::quiet_NaN(); }));
    CHECK(refused([](auto &bad) { bad[1].area[2] = -1; }));
    CHECK(refused([](auto &bad) { bad[1].gaps[3] = -1; }));
    CHECK(refused([](auto &bad) { bad[1].gaps[0] = std::numeric_limits<float>::infinity(); }));
    CHECK(refused([](auto &bad) { bad[0].pulls = 16; }));
    CHECK(refused([](auto &bad) { bad[0].anchors = 16; }));
    CHECK(refused([](auto &bad) {
        for (uint32_t id = 100; bad.size() < 1025; ++id) {
            bad.push_back({id, {0, 0, 1, 1}, {}, 0, 0});
        }
    }));
}

CASE("only the bridge keeps its windows above and below, and hears when the user does it")
{
    World world;
    Trusted bridge(world, 2);
    Peer &peer = bridge.peer;
    const uint32_t root = peer.layer();
    const uint32_t own = peer.window(root);
    const uint32_t change = peer.transaction();
    kdp::window::set_manner(peer.channel, own, 0, 8);
    peer.talk();
    peer.answer(own);
    peer.colored(change, root, 100, 60, {1, 0, 0, 1});
    kdp::transaction::commit(peer.channel, change, 1);
    peer.talk();
    world.step();
    Trusted shell(world, 1);
    const uint32_t desk = shell.peer.desk();
    shell.peer.talk();
    const uint32_t window = newest(world);
    const auto told = [&](uint32_t states) {
        shell.peer.talk();
        peer.talk();
        world.step();
        peer.talk();
        shell.peer.talk();
        CHECK((shell.peer.last("states").b & (16384 | 32768)) == states);
        CHECK((peer.last("configure").b & (16384 | 32768)) == states);
    };
    kdp::window::set_state(peer.channel, own, 16384, 1);
    told(16384);
    kdp::window::set_state(peer.channel, own, 32768, 1);
    told(32768);
    kdp::window::set_state(peer.channel, own, 32768, 0);
    told(0);
    kdp::desk::set_state(shell.peer.channel, desk, window, 16384, 1);
    told(16384);
    CHECK(peer.count("error") == 0 && shell.peer.count("error") == 0);

    Shown plain(world, 100, 60, {1, 0, 0, 1});
    kdp::window::set_state(plain.peer.channel, plain.window, 16384, 1);
    for (int i = 0; i < 10 && plain.peer.open; ++i) {
        plain.peer.talk();
    }
    CHECK(plain.peer.last("error").a == 6 && !plain.peer.open);
}

CASE("the keys go back to the active window when the desk dies")
{
    World world;
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    shown.peer.seat();
    shown.peer.talk();
    {
        Trusted shell(world, 1);
        kdp::desk::hold_keys(shell.peer.channel, shell.peer.desk(), 2);
        shell.peer.talk();
    }
    world.settle();
    world.screen.input().keyChanged(world.now, KEY_A, true);
    shown.peer.talk();
    CHECK(shown.peer.count("key down") == 1);
}

CASE("bad streams are refused")
{
    const auto refused = [](uint32_t kind, Rect area, float scale, uint32_t options) {
        World world;
        Trusted trusted(world);
        trusted.peer.stream(trusted.peer.capture(), kind, 5, area, scale, options);
        trusted.peer.talk();
        return trusted.peer.count("error") == 1;
    };
    CHECK(refused(0, {0, 0, 10, 10}, 1, 0));
    CHECK(refused(3, {0, 0, 10, 10}, 1, 0));
    CHECK(refused(2, {0, 0, 0, 10}, 1, 0));
    CHECK(refused(2, {0, 0, 20000, 10}, 1, 0));
    CHECK(refused(2, {2e6f, 0, 10, 10}, 1, 0));
    CHECK(refused(2, {0, 0, 10, 10}, 0, 0));
    CHECK(refused(1, {}, 0.0005f, 0));
    CHECK(refused(1, {}, 1, 16));
    CHECK(!refused(1, {}, 0, 0));
    CHECK(!refused(1, {}, 1, 15));
}

CASE("brightness and night light change the screen and not the pictures taken of it")
{
    World world(severalModes, 1.0f);
    Shown white(world, 200, 100, {1, 1, 1, 1});
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t screens = peer.screens();
    peer.talk();
    const uint32_t name = peer.last("screen").a;
    const std::array<uint8_t, 4> plain = world.screen.pixel(150, 120);
    CHECK(plain[0] == 255 && plain[1] == 255 && plain[2] == 255);
    kdp::screens::set(peer.channel, screens, name, 1, 0, 0, 0, 1, 0, 0);
    kdp::screens::apply(peer.channel, screens, 1);
    peer.talk();
    CHECK(peer.last("applied").b == 1 && peer.last("state").y == 0);
    CHECK(Displays::parse(world.kept).brightness(severalModes.monitor) == 0);
    int frames = 0;
    while (world.step()) {
        ++frames;
        CHECK(frames < 40);
    }
    CHECK(frames >= 19 && frames <= 22);
    const int darkest = static_cast<int>(std::lround(255 * std::pow(5.0 / 200, 1 / 2.2)));
    CHECK(is(world, 150, 120, {darkest, darkest, darkest}));

    const size_t bytes = 8 * 8 * 4;
    kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    CHECK(ftruncate(memory.get(), static_cast<off_t>(bytes)) == 0);
    fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    kdp::connection::get_capture(peer.channel, home, 900);
    kdp::capture::area(peer.channel, 900, 1, kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 0)), 8, 8, 32, 146, 116, 1, 0);
    peer.channel.flush();
    std::array<uint8_t, 4> taken{};
    for (int i = 0; i < 200 && taken[3] == 0; ++i) {
        world.loop.turn(5);
        CHECK(pread(memory.get(), taken.data(), 4, 4 * (8 * 4 + 4)) == 4);
    }
    CHECK(taken[0] == 255 && taken[1] == 255 && taken[2] == 255);
}

CASE("a picture of one pixel shows that pixel of the screen")
{
    constexpr float scale = 1.05f;
    constexpr uint32_t width = 700, height = 500;
    World world({1920, 1080, 60000}, scale);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    std::vector<uint32_t> pixels(size_t(width) * height);
    for (size_t at = 0; at < pixels.size(); ++at) {
        pixels[at] = 0xff000000 | static_cast<uint32_t>(at * 2654435761u >> 8);
    }
    kdp::UniqueFd file(memfd_create("noise", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    CHECK(write(file.get(), pixels.data(), pixels.size() * 4) == static_cast<ssize_t>(pixels.size() * 4));
    fcntl(file.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    const uint32_t root = peer.layer(), window = peer.window(root), change = peer.transaction(), buffer = peer.buffer(std::move(file), width, height);
    peer.talk();
    peer.answer(window);
    kdp::transaction::set_size(peer.channel, change, root, width / scale, height / scale);
    kdp::transaction::set_buffer(peer.channel, change, root, buffer, scale);
    kdp::transaction::commit(peer.channel, change, 1);
    peer.talk();
    world.rest();
    const Rect place = *world.engine.desktop().place(newest(world));
    const int left = static_cast<int>(std::lround(place.x * scale)), top = static_cast<int>(std::lround(place.y * scale));
    const uint32_t camera = peer.capture();
    for (int step = 0; step < 40; ++step) {
        const int x = left + 3 + step * 17, y = top + 2 + step * 12;
        kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
        CHECK(ftruncate(memory.get(), 4) == 0);
        fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
        kdp::capture::area(peer.channel, camera, static_cast<uint32_t>(step), kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 0)), 1, 1, 4,
                           static_cast<float>(x) / scale, static_cast<float>(y) / scale, scale, 0);
        peer.channel.flush();
        std::array<uint8_t, 4> taken{};
        for (int i = 0; i < 200 && taken[3] == 0; ++i) {
            world.loop.turn(5);
            CHECK(pread(memory.get(), taken.data(), 4, 0) == 4);
        }
        CHECK(is(world, x, y, {taken[2], taken[1], taken[0]}));
    }
}

CASE("the old look of the windows stays for a moment and then melts into the new one")
{
    World world;
    Acting acting(world);
    Trusted shell(world);
    const uint32_t desk = shell.peer.desk();
    Shown program(world, 100, 80);
    const Rect place = *world.engine.desktop().place(newest(world));
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    const auto blend = [&](uint32_t delay) {
        kdp::desk::blend(shell.peer.channel, desk, delay);
        shell.peer.talk();
    };
    uint32_t serial = 1;
    const auto paint = [&](Shown &shown, float width, float height, Color color) {
        shown.peer.colored(shown.change, shown.root, width, height, color);
        kdp::transaction::commit(shown.peer.channel, shown.change, ++serial);
        shown.peer.talk();
    };
    const auto pass = [&](int milliseconds) {
        for (const Nanoseconds end = world.now + Nanoseconds{milliseconds} * 1000000; world.now < end;) {
            world.step();
        }
    };

    world.screen.input().pointerPlaced(world.now, 0.99f, 0.99f);
    pass(1000);
    blend(200);
    const Nanoseconds start = world.now;
    paint(program, 100, 80, {0, 0, 1, 1});
    pass(100);
    CHECK(is(world, x + 50, y + 40, {255, 0, 0}) && is(world, x - 1, y + 40, {0, 0, 0}));
    kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    CHECK(ftruncate(memory.get(), 100 * 80 * 4) == 0);
    fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    CHECK(world.engine.desktop().takeWindow(SharedCanvas::map(memory, 100, 80, 400), newest(world), 1, [](bool, Nanoseconds) {}));
    std::array<uint8_t, 4> taken{};
    for (int i = 0; i < 200 && taken[3] == 0; ++i) {
        world.loop.turn(5);
        CHECK(pread(memory.get(), taken.data(), 4, 4 * (40 * 100 + 50)) == 4);
    }
    CHECK(taken[2] == 0 && taken[0] == 255);
    acting.speed = 0;
    Shown other(world, 20, 20, {0, 1, 0, 1});
    acting.speed = 1;
    const Rect beside = *world.engine.desktop().place(newest(world));
    world.step();
    CHECK(is(world, static_cast<int>(beside.x) + 10, static_cast<int>(beside.y) + 10, {0, 255, 0}));
    other.peer.channel.close();
    world.step();

    std::map<int, int> reds;
    while (world.step()) {
        const auto passed = static_cast<int>((world.now - start) / 1000000);
        const std::array<uint8_t, 4> pixel = world.screen.pixel(x + 5, y + 70);
        CHECK(std::abs(pixel[0] + pixel[2] - 255) <= 2 && pixel[1] == 0);
        reds[passed] = pixel[0];
        CHECK(passed < 700);
    }
    const auto redAt = [&](int time) {
        return reds.lower_bound(time)->second;
    };
    CHECK(redAt(150) == 255 && redAt(200) >= 254);
    CHECK(std::abs(redAt(300) - 239) <= 6 && std::abs(redAt(400) - 127) <= 26 && std::abs(redAt(500) - 16) <= 6);
    CHECK(reds.rbegin()->second == 0 && reds.rbegin()->first >= 600 && reds.rbegin()->first < 650);
    CHECK(is(world, x + 50, y + 40, {0, 0, 255}));

    blend(100);
    paint(program, 100, 80, {0, 1, 0, 1});
    pass(50);
    blend(1000);
    paint(program, 50, 40, {1, 1, 1, 1});
    pass(20);
    const Rect small = *world.engine.desktop().place(newest(world));
    CHECK(small.width == 50 && small.height == 40);
    CHECK(is(world, static_cast<int>(small.x) + 48, static_cast<int>(small.y) + 38, {0, 0, 255}) && is(world, static_cast<int>(small.x) + 52, static_cast<int>(small.y) + 38, {0, 0, 0}));
    pass(500);
    world.rest();
    CHECK(!world.screen.waiting());
    CHECK(is(world, static_cast<int>(small.x) + 48, static_cast<int>(small.y) + 38, {255, 255, 255}));

    const auto keeps = [&](Color color, std::array<int, 3> before) {
        blend(100);
        paint(program, 50, 40, color);
        pass(20);
        const bool old = world.screen.pixel(static_cast<int>(small.x) + 5, static_cast<int>(small.y) + 5) == std::array<uint8_t, 4>{uint8_t(before[0]), uint8_t(before[1]), uint8_t(before[2]), 255};
        pass(600);
        return old;
    };
    CHECK(keeps({0, 0, 1, 1}, {255, 255, 255}));
    acting.speed = 0;
    CHECK(!keeps({1, 0, 0, 1}, {0, 0, 255}));
    acting.speed = 1;
    kdp::desk::hold_keys(shell.peer.channel, desk, 1);
    CHECK(!keeps({0, 0, 1, 1}, {255, 0, 0}));
    kdp::desk::hold_keys(shell.peer.channel, desk, 0);
    CHECK(keeps({1, 0, 0, 1}, {0, 0, 255}));
    kdp::window::set_opacity(program.peer.channel, program.window, 0.6f);
    program.peer.talk();
    pass(100);
    CHECK(keeps({0, 0, 1, 1}, {153, 0, 0}));
    kdp::window::set_opacity(program.peer.channel, program.window, 1);
    CHECK(keeps({1, 0, 0, 1}, {0, 0, 255}));
    kdp::desk::set_state(shell.peer.channel, desk, static_cast<uint32_t>(newest(world)), FullScreen, 1);
    shell.peer.talk();
    program.peer.talk();
    program.peer.answer(program.window);
    paint(program, 400, 300, {1, 0, 0, 1});
    pass(600);
    CHECK(is(world, 2, 2, {255, 0, 0}));
    blend(100);
    paint(program, 400, 300, {0, 0, 1, 1});
    pass(20);
    CHECK(is(world, 2, 2, {0, 0, 255}));
    CHECK(shell.peer.count("error") == 0);

    kdp::desk::blend(shell.peer.channel, desk, 60001);
    shell.peer.talk();
    CHECK(shell.peer.last("error").a == 5);
    Trusted wrong(world, 2);
    kdp::desk::blend(wrong.peer.channel, wrong.peer.desk(), 100);
    wrong.peer.talk();
    CHECK(wrong.peer.last("error").a == 6);
}

CASE("the old look is the look the screen had, also of framed and glass windows between pixels")
{
    constexpr int width = 640;
    constexpr int height = 480;
    World world({width, height, 60000}, 1.05f);
    Acting acting(world);
    acting.speed = 0;
    Ornament ornament;
    ornament.on = true;
    ornament.looks.resting = {12, 1, {0, 1, 0, 0.6f}, 20, {0, 0, 0, 0.5f}};
    ornament.looks.lit = ornament.looks.resting;
    world.engine.desktop().setOrnament(ornament);
    world.screen.input().pointerPlaced(world.now, 0.99f, 0.99f);
    Trusted shell(world);
    const uint32_t desk = shell.peer.desk();
    constexpr std::array<Rect, 4> places{{{20.3f, 30.7f, 300, 220}, {180, 90.5f, 233, 171}, {250.9f, 200, 301, 180}, {40, 180.2f, 200, 201}}};
    constexpr std::array<Color, 4> before{{{1, 1, 1, 1}, {1, 0, 0, 1}, {0.2f, 0.4f, 1, 0.4f}, {0.9f, 0.8f, 0.1f, 1}}};
    std::vector<std::unique_ptr<Shown>> programs;
    std::vector<uint32_t> panes;
    for (size_t at = 0; at < places.size(); ++at) {
        Shown &shown = *programs.emplace_back(std::make_unique<Shown>(world, places[at].width, places[at].height, before[at]));
        const uint32_t pane = panes.emplace_back(shown.peer.layer());
        kdp::transaction::set_parent(shown.peer.channel, shown.change, pane, shown.root);
        kdp::transaction::set_property(shown.peer.channel, shown.change, pane, 1, 11.4f);
        kdp::transaction::set_property(shown.peer.channel, shown.change, pane, 2, -7);
        shown.peer.colored(shown.change, pane, 90, 60, {0.1f, 0.7f, 0.5f, 0.7f});
        if (at == 2) {
            kdp::transaction::set_property(shown.peer.channel, shown.change, shown.root, 5, 6);
        }
        kdp::transaction::commit(shown.peer.channel, shown.change, 2);
        shown.peer.talk();
        world.engine.desktop().setPlace(newest(world), {places[at].x, places[at].y});
    }
    world.rest();
    acting.speed = 1;
    const auto screen = [&] {
        std::vector<std::array<uint8_t, 4>> pixels;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                pixels.push_back(world.screen.pixel(x, y));
            }
        }
        return pixels;
    };
    const auto differing = [](const auto &one, const auto &other, int allowed) {
        int count = 0;
        for (size_t at = 0; at < one.size(); ++at) {
            count += std::abs(one[at][0] - other[at][0]) > allowed || std::abs(one[at][1] - other[at][1]) > allowed || std::abs(one[at][2] - other[at][2]) > allowed;
        }
        return count;
    };
    const auto old = screen();
    kdp::desk::blend(shell.peer.channel, desk, 200);
    shell.peer.talk();
    for (size_t at = 0; at < programs.size(); ++at) {
        Shown &shown = *programs[at];
        shown.peer.colored(shown.change, shown.root, places[at].width, places[at].height, {0, 0, 0, at == 2 ? 0.4f : 1.0f});
        shown.peer.colored(shown.change, panes[at], 90, 60, {1, 1, 1, 1});
        kdp::transaction::commit(shown.peer.channel, shown.change, 3);
        shown.peer.talk();
    }
    for (int i = 0; i < 6; ++i) {
        world.step();
    }
    const auto kept = screen();
    CHECK(differing(old, kept, 6) == 0 && differing(old, kept, 2) < 60);
    while (world.step()) { }
    CHECK(differing(old, screen(), 100) > 100000);
    CHECK(shell.peer.count("error") == 0);
}

CASE("night light tints evenly over its time")
{
    World world(severalModes, 1.0f);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t screens = peer.screens();
    Shown white(world, 200, 100, {1, 1, 1, 1});
    world.rest();
    CHECK(is(world, 150, 120, {255, 255, 255}));
    kdp::screens::set_warmth(peer.channel, screens, 4500, 200);
    peer.talk();
    int frames = 0;
    while (world.step()) {
        ++frames;
        CHECK(frames < 40);
    }
    CHECK(frames >= 11 && frames <= 15);
    CHECK(is(world, 150, 120, {255, 221, 188}));
    kdp::screens::set_warmth(peer.channel, screens, 6500, 0);
    peer.talk();
    world.rest();
    CHECK(is(world, 150, 120, {255, 255, 255}, 0));
}

CASE("a backlight takes over the brightness")
{
    World world(severalModes, 1.0f);
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t screens = peer.screens();
    peer.talk();
    const uint32_t name = peer.last("screen").a;
    kdp::screens::set_backlight(peer.channel, screens, name, 1, 0.4f);
    peer.talk();
    world.rest();
    peer.talk();
    CHECK(std::abs(peer.last("state").y - 0.4f) < 1e-3f);
    CHECK(peer.last("state").time == 2);
    CHECK(std::abs(peer.last("light").x - 0.4f) < 1e-3f);
    kdp::screens::dim(peer.channel, screens, name, 0.5f);
    peer.talk();
    world.rest();
    peer.talk();
    CHECK(std::abs(peer.last("light").x - 0.2f) < 1e-3f);
    CHECK(std::abs(peer.last("state").y - 0.4f) < 1e-3f);
    kdp::screens::set_backlight(peer.channel, screens, name, 2, 0.9f);
    peer.talk();
    CHECK(std::abs(peer.last("state").y - 0.4f) < 1e-3f);
}

CASE("wrong requests about the screens end the connection")
{
    World world(severalModes, 1.0f);
    struct Mistake {
        const char *name;
        uint32_t code;
        std::function<void(Peer &, uint32_t)> make;
    };
    const float bad = 1e30f;
    const std::vector<Mistake> mistakes = {
        {"a huge scale", 5, [&](Peer &p, uint32_t id) { kdp::screens::set(p.channel, id, 1, 1, 0, 0, 0, bad, 0, 1); }},
        {"too small", 5, [](Peer &p, uint32_t id) { kdp::screens::set(p.channel, id, 1, 1, 0, 0, 0, 0.1f, 0, 1); }},
        {"far away", 5, [](Peer &p, uint32_t id) { kdp::screens::set(p.channel, id, 1, 1, 0, 0x7fffffff, 0, 1, 0, 1); }},
        {"too bright", 5, [](Peer &p, uint32_t id) { kdp::screens::set(p.channel, id, 1, 1, 0, 0, 0, 1, 0, 1.5f); }},
        {"neither on nor off", 5, [](Peer &p, uint32_t id) { kdp::screens::set(p.channel, id, 1, 2, 0, 0, 0, 1, 0, 1); }},
        {"too many", 7, [](Peer &p, uint32_t id) {
             for (int i = 0; i < 65; ++i) {
                 kdp::screens::set(p.channel, id, 1, 1, 0, 0, 0, 1, 0, 1);
             }
         }},
        {"dark light", 5, [](Peer &p, uint32_t id) { kdp::screens::dim(p.channel, id, 1, -1); }},
        {"an unknown backlight", 5, [](Peer &p, uint32_t id) { kdp::screens::set_backlight(p.channel, id, 1, 3, 0); }},
        {"a cold night", 5, [](Peer &p, uint32_t id) { kdp::screens::set_warmth(p.channel, id, 999, 0); }},
        {"a long night", 5, [](Peer &p, uint32_t id) { kdp::screens::set_warmth(p.channel, id, 4500, 3600001); }},
        {"three lists", 7, [](Peer &p, uint32_t) { p.screens(); p.screens(); }},
    };
    for (const Mistake &mistake : mistakes) {
        Trusted trusted(world);
        mistake.make(trusted.peer, trusted.peer.screens());
        for (int i = 0; i < 10 && trusted.peer.open; ++i) {
            trusted.peer.talk();
        }
        if (trusted.peer.last("error").a != mistake.code || trusted.peer.open) {
            check::fail(__FILE__, __LINE__, std::string(mistake.name) + ": error " + std::to_string(trusted.peer.last("error").a));
        }
    }
    Trusted twice(world);
    twice.peer.screens();
    twice.peer.screens();
    twice.peer.talk();
    CHECK(twice.peer.open && twice.peer.count("screen") == 2);
    Trusted stranger(world, 2 | 4 | 8);
    stranger.peer.screens();
    stranger.peer.talk();
    CHECK(stranger.peer.last("error").a == 6);
}

CASE("the bridge and the desk hear whether fingers and pens or something else is used")
{
    World world;
    Trusted desk(world), early(world, 1 | 2), late(world, 1 | 2);
    desk.peer.seat();
    desk.peer.desk();
    kdp::connection::report_input_method(early.peer.channel, home, 9);
    early.peer.talk();
    desk.peer.talk();
    CHECK(desk.peer.last("keyboard state").a == 9);
    CHECK(early.peer.count("touching") == 0);

    auto &input = world.screen.input();
    const auto told = [&](uint32_t on, size_t times) {
        world.rest();
        early.peer.talk();
        desk.peer.talk();
        CHECK(early.peer.count("touching") == times && early.peer.last("touching").a == on);
        CHECK(desk.peer.last("keyboard state").a == (on ? 25u : 9u));
    };
    input.touchDown(world.now, 1, 0.5f, 0.5f);
    told(1, 1);
    input.touchMoved(world.now, 1, 0.6f, 0.5f);
    input.touchUp(world.now, 1);
    told(1, 1);
    input.pointerPlaced(world.now, 0.3f, 0.3f);
    told(0, 2);
    input.touchDown(world.now, 1, 0.5f, 0.5f);
    input.touchUp(world.now, 1);
    told(1, 3);
    input.keyChanged(world.now, KEY_A, true);
    input.keyChanged(world.now, KEY_A, false);
    told(0, 4);
    input.touchDown(world.now, 1, 0.5f, 0.5f);
    input.touchUp(world.now, 1);
    told(1, 5);

    early.peer.channel.close();
    world.rest();
    kdp::connection::report_input_method(late.peer.channel, home, 1);
    late.peer.talk();
    CHECK(late.peer.last("touching").a == 1);
    kdp::connection::report_input_method(late.peer.channel, home, 16);
    late.peer.talk();
    CHECK(late.peer.last("error").a == 6 && !late.peer.open);
}

CASE("a closed window is still seen while it leaves")
{
    enum class Way { Destroyed, Emptied, Disconnected };
    for (const Way way : {Way::Destroyed, Way::Emptied, Way::Disconnected}) {
        World world;
        Acting acting(world);
        auto shown = std::make_unique<Shown>(world);
        CHECK(is(world, 150, 120, {0, 0, 0}, 90));
        world.rest();
        for (int i = 0; i < 50; ++i) {
            world.step();
        }
        CHECK(is(world, 150, 120, {255, 0, 0}) && !world.screen.waiting());
        Peer &peer = shown->peer;
        if (way == Way::Destroyed) {
            kdp::window::destroy(peer.channel, shown->window);
            kdp::layer::destroy(peer.channel, shown->root);
            peer.talk();
        } else if (way == Way::Emptied) {
            const uint32_t buffer = peer.buffer(200, 100, 0xffff0000);
            kdp::transaction::set_buffer(peer.channel, shown->change, shown->root, buffer, 1);
            kdp::transaction::set_size(peer.channel, shown->change, shown->root, 0, 0);
            kdp::transaction::commit(peer.channel, shown->change, 2);
            peer.talk();
            for (int i = 0; i < 4; ++i) {
                world.step();
                peer.talk();
            }
            CHECK(is(world, 150, 120, {255, 0, 0}));
            kdp::transaction::set_color(peer.channel, shown->change, shown->root, 0, 0, 0, 0);
            kdp::transaction::set_buffer(peer.channel, shown->change, shown->root, 0, 1);
            kdp::transaction::commit(peer.channel, shown->change, 3);
            peer.talk();
        } else {
            shown.reset();
        }
        world.step();
        CHECK(world.screen.pixel(150, 120)[0] > 200);
        for (int i = 0; i < 3; ++i) {
            world.step();
        }
        const int half = world.screen.pixel(150, 120)[0];
        CHECK(half > 60 && half < 220);
        for (int i = 0; i < 12; ++i) {
            world.step();
        }
        CHECK(is(world, 150, 120, {0, 0, 0}) && !world.screen.waiting());
    }
}

CASE("the dock's launch fills the screen before the program is there")
{
    World world;
    Acting acting(world);
    Trusted dock(world);
    const uint32_t desk = dock.peer.desk();
    kdp::desk::launch(dock.peer.channel, desk, "org.kde.kate", 180, 270, 40, 20, Peer::memory(64, 64, 0xffffff00, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE), 64);
    dock.peer.talk();
    for (int i = 0; i < 36; ++i) {
        world.step();
    }
    CHECK(is(world, 150, 120, {255, 255, 0}, 3) && is(world, 60, 40, {0, 0, 255}, 3));
    Shown shown(world, 200, 100);
    CHECK(shown.peer.open);
    for (int i = 0; i < 60; ++i) {
        world.step();
    }
    CHECK(is(world, 150, 120, {255, 0, 0}) && is(world, 60, 40, {0, 0, 0}) && !world.screen.waiting());
}

CASE("a launch grows under the dock, and a window set aside is nowhere")
{
    World world;
    Acting acting(world);
    Trusted shell(world, 1 | 2 | 4);
    Peer &peer = shell.peer;
    const uint32_t desk = peer.desk();
    peer.talk();
    const auto docked = [&](float width, float height, Color color, uint32_t level, uint32_t type, uint32_t traits) {
        const uint32_t root = peer.layer();
        const uint32_t window = peer.window(root, 16);
        const uint32_t change = peer.transaction();
        kdp::window::set_manner(peer.channel, window, type, traits);
        kdp::window::set_level(peer.channel, window, level);
        kdp::window::set_dock(peer.channel, window, 0, 8, width, height, 0, 0, 0, 0, 0);
        peer.talk();
        peer.answer(window);
        peer.colored(change, root, width, height, color);
        kdp::transaction::commit(peer.channel, change, 1);
        peer.talk();
        for (int i = 0; i < 40; ++i) {
            world.step();
        }
        peer.talk();
    };
    docked(100, 40, {0, 1, 0, 1}, 3, static_cast<uint32_t>(WindowType::Dock), 0);
    CHECK(is(world, 200, 290, {0, 255, 0}) && peer.hints.size() == 1);
    docked(1, 1, {0, 0, 0, 0}, 9, static_cast<uint32_t>(WindowType::Normal), Aside);
    CHECK(peer.hints.size() == 1);
    kdp::desk::launch(peer.channel, desk, "org.kde.kate", 180, 270, 40, 20, Peer::memory(64, 64, 0xffffff00, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE), 64);
    peer.talk();
    for (int i = 0; i < 36; ++i) {
        world.step();
        CHECK(is(world, 200, 290, {0, 255, 0}));
    }
    CHECK(is(world, 150, 120, {255, 255, 0}, 3) && is(world, 60, 40, {0, 0, 255}, 3) && is(world, 60, 290, {0, 0, 255}, 3));
}

std::vector<std::byte> shapes(std::initializer_list<uint32_t> values)
{
    const auto data = std::as_bytes(std::span(values.begin(), values.size()));
    return {data.begin(), data.end()};
}

CASE("the class of a window and what its rules leave behind reach the shell")
{
    World world;
    Trusted trusted(world);
    Peer &shell = trusted.peer;
    shell.desk();
    const std::string file = world.directory.path + "/rules";
    CHECK(bool(std::ofstream(file) << "[General]\nrules=a\n[a]\naboverule=5\nabove=true\nbelowrule=4\nbelow=true\n"));
    world.engine.desktop().setRules(RuleBook::read(Settings::read({file})));
    std::filesystem::remove(file);
    Shown shown(world);
    shell.talk();
    const uint32_t number = world.engine.desktop().focused();
    const auto told = [&] {
        std::vector<std::string> all;
        for (const Heard &one : shell.heard) {
            if (one.what == "rule") {
                all.push_back(one.text);
            }
        }
        return all;
    };
    CHECK(shell.last("class").a == number && shell.last("class").text.starts_with("test-server|") && shell.last("class").text.ends_with("||"));
    CHECK(told() == std::vector<std::string>{"a|aboverule|"});
    kdp::window::set_class(shown.peer.channel, shown.window, "one", "One", "main", "work");
    shown.peer.talk();
    world.engine.desktop().setState(number, KeptBelow, false);
    world.step();
    shell.talk();
    CHECK(shell.last("class").text == "one|One|main|work" && shell.count("class") == 2);
    CHECK((told() == std::vector<std::string>{"a|aboverule|", "a|below|false"}));
}

CASE("the icons of a window reach the shell, and only the shell chooses the ones of the task bar")
{
    World world;
    Trusted trusted(world);
    Peer &shell = trusted.peer;
    const uint32_t desk = shell.desk();
    Shown shown(world);
    Peer &program = shown.peer;
    const uint32_t window = shown.window;
    shell.talk();
    const uint32_t number = world.engine.desktop().focused();
    constexpr int sealed = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE;
    kdp::window::set_icon(program.channel, window, "first");
    kdp::window::set_icon_pictures(program.channel, window, Peer::memory(8, 10, 0, sealed), shapes({8, 8, 1, 4, 4, 2}));
    program.talk();
    world.step();
    shell.talk();
    CHECK(shell.last("icon").text == "first" && shell.last("icon").a == number);
    CHECK(shell.last("icon pictures").a == number && shell.last("icon pictures").b == 24);
    kdp::window::set_icon(program.channel, window, "first");
    program.talk();
    world.step();
    shell.talk();
    CHECK(shell.count("icon") == 2 && shell.count("icon pictures") == 1);
    kdp::desk::set_task_icon(shell.channel, desk, number, "chosen");
    shell.talk();
    world.step();
    shell.talk();
    CHECK(shell.last("task icon").text == "chosen" && !shell.count("task pictures"));
    kdp::desk::set_task_icon(shell.channel, desk, number, "");
    kdp::desk::set_task_pictures(shell.channel, desk, number, Peer::memory(8, 8, 0, sealed), shapes({8, 8, 1}));
    kdp::desk::set_task_icon(shell.channel, desk, 999, "nobody");
    shell.talk();
    world.step();
    shell.talk();
    CHECK(shell.last("task icon").text.empty() && shell.last("task pictures").b == 12 && shell.open);
    kdp::desk::set_task_title(shell.channel, desk, number, "first (waiting)");
    shell.talk();
    world.step();
    shell.talk();
    CHECK(shell.last("task title").text == "first (waiting)" && shell.last("task title").a == number && shell.count("task title") == 1);
    kdp::desk::set_task_title(shell.channel, desk, number, "");
    shell.talk();
    world.step();
    shell.talk();
    CHECK(shell.last("task title").text.empty() && shell.count("task title") == 2);
    for (const char *keys : {"Meta+X", ""}) {
        kdp::desk::set_window_keys(shell.channel, desk, number, keys);
        shell.talk();
        world.step();
        shell.talk();
        CHECK(shell.last("keys").text == keys && shell.last("keys").a == number && !shell.last("keys").b);
    }
    CHECK(shell.count("keys") == 2);
    for (const int kind : {0, 1, 2, 3}) {
        Peer plain(world);
        const uint32_t own = plain.desk();
        if (kind == 2) {
            kdp::desk::set_task_title(plain.channel, own, number, "mine");
        } else if (kind == 3) {
            kdp::desk::set_window_keys(plain.channel, own, number, "Meta+X");
        } else if (kind == 1) {
            kdp::desk::set_task_pictures(plain.channel, own, number, Peer::memory(8, 8, 0, sealed), shapes({8, 8, 1}));
        } else {
            kdp::desk::set_task_icon(plain.channel, own, number, "mine");
        }
        plain.talk();
        CHECK(plain.last("error").a == 6);
    }
}

CASE("a window that does not respond is marked for the shell and gets no other size")
{
    World world;
    Trusted trusted(world);
    Peer &shell = trusted.peer;
    shell.desk();
    Shown shown(world);
    Peer &program = shown.peer;
    shell.talk();
    const size_t sizes = program.count("configure");
    CHECK(!(shell.last("states").b & 262144));
    for (const uint32_t silent : {1u, 0u}) {
        kdp::window::set_state(program.channel, shown.window, 262144, silent);
        program.talk();
        world.step();
        shell.talk();
        program.talk();
        CHECK(bool(shell.last("states").b & 262144) == bool(silent) && shell.last("states").b & 1);
    }
    CHECK(program.count("configure") == sizes && program.open);
}

CASE("only a bridge listens in on keys, and it hears the special ones")
{
    World world;
    Trusted bridge(world, 2);
    kdp::connection::overhear(bridge.peer.channel, home, 1, 1);
    bridge.peer.talk();
    auto &input = world.screen.input();
    const auto hears = [&](uint32_t key) {
        const size_t before = bridge.peer.count("hears down");
        const size_t ups = bridge.peer.count("hears up");
        input.keyChanged(world.now, key, true);
        input.keyChanged(world.now, key, false);
        bridge.peer.talk();
        CHECK(bridge.peer.count("hears down") - before == bridge.peer.count("hears up") - ups);
        CHECK(bridge.peer.count("hears down") == before || (bridge.peer.last("hears up").a == key && bridge.peer.last("hears up").time == static_cast<uint64_t>(world.now)));
        return bridge.peer.count("hears down") - before == 1;
    };
    for (const uint32_t key : {KEY_ESC, KEY_TAB, KEY_ENTER, KEY_BACKSPACE, KEY_F1, KEY_F12, KEY_LEFTCTRL, KEY_RIGHTALT, KEY_LEFTSHIFT, KEY_LEFTMETA, KEY_CAPSLOCK,
                               KEY_CAPSLOCK, KEY_HOME, KEY_DELETE, KEY_KPENTER, KEY_VOLUMEUP, KEY_PLAYPAUSE}) {
        CHECK(hears(key));
    }
    for (const uint32_t key : {KEY_A, KEY_1, KEY_SPACE, KEY_MINUS, KEY_KPASTERISK, KEY_KPPLUS}) {
        CHECK(!hears(key));
    }
    CHECK(bridge.peer.last("hears modifiers").a == 0);
    input.keyChanged(world.now, KEY_LEFTCTRL, true);
    bridge.peer.talk();
    CHECK(bridge.peer.last("hears modifiers").a == 1 << 2);
    CHECK(!hears(KEY_A));
    kdp::connection::overhear(bridge.peer.channel, home, 2, 0);
    bridge.peer.talk();
    CHECK(hears(KEY_A));
    input.keyChanged(world.now, KEY_LEFTCTRL, false);
    CHECK(bridge.peer.open);

    for (const auto &[roles, mode, buttons] : {std::array<uint32_t, 3>{1, 2, 0}, {2, 4, 0}, {2, 2, 2}}) {
        Trusted wrong(world, roles);
        kdp::connection::overhear(wrong.peer.channel, home, mode, buttons);
        wrong.peer.talk();
        CHECK(wrong.peer.last("error").a == 6);
    }
}

CASE("the desk hands on a press on a title bar and takes a window along to another desktop")
{
    World world;
    Trusted trusted(world);
    Peer &shell = trusted.peer;
    const uint32_t desk = shell.desk();
    kdp::desk::offer_frames(shell.channel, desk, 0, 20, 0, 0, 8, 20);
    shell.talk();
    Shown shown(world, 100, 60, {1, 0, 0, 1});
    const WindowId first = newest(world);
    Shown other(world, 50, 30, {0, 1, 0, 1});
    CHECK(world.engine.desktop().focused() == newest(world));
    kdp::desk::press_bar(shell.channel, desk, first, 0x111, 7, 30, 40);
    shell.talk();
    CHECK(shell.last("menu_wanted").a == first && shell.last("menu_wanted").x == 30 && shell.last("menu_wanted").y == 40);
    CHECK(world.engine.desktop().focused() != first);
    kdp::desk::press_bar(shell.channel, desk, first, 0x110, 8, 30, 40);
    shell.talk();
    CHECK(world.engine.desktop().focused() == first && shell.count("menu_wanted") == 1);

    Trusted second(world);
    const uint32_t idle = second.peer.desk();
    kdp::desk::press_bar(second.peer.channel, idle, newest(world), 0x110, 9, 0, 0);
    second.peer.talk();
    CHECK(world.engine.desktop().focused() == first && second.peer.open);

    const std::string here = "6b647000-0000-4000-8000-000000000001";
    const std::string there = "6b647000-0000-4000-8000-000000000002";
    kdp::desk::stage_desktop(shell.channel, desk, here, "One");
    kdp::desk::stage_desktop(shell.channel, desk, there, "Two");
    kdp::desk::set_desktops(shell.channel, desk, 1, here);
    kdp::desk::set_window_desktops(shell.channel, desk, first, here);
    kdp::desk::carry(shell.channel, desk, first, there);
    shell.talk();
    CHECK(shell.open && world.engine.desktop().focused() == first);
    for (const bool carries : {false, true}) {
        Peer plain(world);
        const uint32_t own = plain.desk();
        if (carries) {
            kdp::desk::carry(plain.channel, own, first, here);
        } else {
            kdp::desk::press_bar(plain.channel, own, first, 0x111, 1, 0, 0);
        }
        plain.talk();
        CHECK(plain.last("error").a == 6);
    }
    CHECK(shell.count("menu_wanted") == 1);
}

CASE("wrong requests about manners, icons and launches end the connection")
{
    World world;
    Acting acting(world);
    constexpr int sealed = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE;
    struct Mistake {
        const char *name;
        uint32_t code;
        std::function<void(Peer &, uint32_t)> make;
    };
    const std::vector<Mistake> mistakes = {
        {"an unknown kind of window", 5, [](Peer &p, uint32_t) { kdp::window::set_manner(p.channel, p.window(p.layer()), 18, 0); }},
        {"an unknown trait", 5, [](Peer &p, uint32_t) { kdp::window::set_manner(p.channel, p.window(p.layer()), 0, 32); }},
        {"an icon nowhere", 5, [](Peer &p, uint32_t id) { kdp::desk::set_icon_place(p.channel, id, 1, 2, 1e30f, 0, 1, 1); }},
        {"no pictures", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), {}); }},
        {"pictures longer than their file", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), shapes({8, 8, 1, 1, 1, 1})); }},
        {"pictures shorter than their file", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), shapes({8, 7, 1})); }},
        {"a picture without its scale", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), shapes({8, 8})); }},
        {"a picture at no scale", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), shapes({8, 8, 0})); }},
        {"an endless picture", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, sealed), shapes({1u << 31, 1u << 31, 1})); }},
        {"pictures that can change", 5, [](Peer &p, uint32_t) { kdp::window::set_icon_pictures(p.channel, p.window(p.layer()), Peer::memory(8, 8, 0, F_SEAL_SHRINK), shapes({8, 8, 1})); }},
        {"wrong pictures for the task bar", 5, [](Peer &p, uint32_t id) { kdp::desk::set_task_pictures(p.channel, id, 1, Peer::memory(8, 8, 0, sealed), shapes({8, 9, 1})); }},
        {"a long name for the task bar", 5, [](Peer &p, uint32_t id) { kdp::desk::set_task_icon(p.channel, id, 1, std::string(4097, 'a')); }},
        {"long keys of a window", 5, [](Peer &p, uint32_t id) { kdp::desk::set_window_keys(p.channel, id, 1, std::string(256, 'a')); }},
        {"a side button on a title bar", 5, [](Peer &p, uint32_t id) { kdp::desk::press_bar(p.channel, id, 1, 0x113, 1, 0, 0); }},
        {"a press on a title bar nowhere", 5, [](Peer &p, uint32_t id) { kdp::desk::press_bar(p.channel, id, 1, 0x110, 1, 1e30f, 0); }},
        {"a long title for the task bar", 5, [](Peer &p, uint32_t id) { kdp::desk::set_task_title(p.channel, id, 1, std::string(4097, 'a')); }},
        {"a picture that can change", 5, [](Peer &p, uint32_t id) { kdp::desk::set_art(p.channel, id, 1, Peer::memory(8, 8, 0, F_SEAL_SHRINK), 8); }},
        {"a picture of another size", 5, [](Peer &p, uint32_t id) { kdp::desk::set_art(p.channel, id, 1, Peer::memory(8, 8, 0, sealed), 9); }},
        {"a huge picture", 5, [](Peer &p, uint32_t id) { kdp::desk::set_art(p.channel, id, 1, Peer::memory(8, 8, 0, sealed), 513); }},
        {"a launch from nowhere", 5, [](Peer &p, uint32_t id) { kdp::desk::launch(p.channel, id, "a", 0, 0, -1, 1, Peer::memory(8, 8, 0, sealed), 8); }},
        {"a launch without its picture", 5, [](Peer &p, uint32_t id) { kdp::desk::launch(p.channel, id, "a", 0, 0, 1, 1, Peer::memory(8, 8, 0, 0), 8); }},
    };
    for (const Mistake &mistake : mistakes) {
        Trusted trusted(world);
        mistake.make(trusted.peer, trusted.peer.desk());
        for (int i = 0; i < 10 && trusted.peer.open; ++i) {
            trusted.peer.talk();
        }
        if (trusted.peer.last("error").a != mistake.code || trusted.peer.open) {
            check::fail(__FILE__, __LINE__, std::string(mistake.name) + ": error " + std::to_string(trusted.peer.last("error").a));
        }
    }
    for (const auto &[type, traits] : {std::pair{2u, 0u}, std::pair{16u, 0u}, std::pair{0u, 2u}, std::pair{0u, 4u}}) {
        Peer plain(world);
        kdp::window::set_manner(plain.channel, plain.window(plain.layer()), type, traits);
        plain.talk();
        CHECK(plain.last("error").a == 6);
    }
    Peer plain(world);
    kdp::window::set_manner(plain.channel, plain.window(plain.layer()), 5, 1);
    plain.talk();
    CHECK(plain.open && !plain.count("error"));
    Trusted known(world);
    kdp::desk::set_icon_place(known.peer.channel, known.peer.desk(), 999, 998, 1, 1, 10, 10);
    known.peer.talk();
    CHECK(known.peer.open);
}

CASE("random requests never bring the engine down")
{
    World world({160, 120, 60000});
    Acting acting(world);
    std::mt19937 random(20261221);
    const auto below = [&](uint32_t limit) {
        return random() % limit;
    };
    const auto number = [&]() -> float {
        static constexpr float some[] = {0, 1, -1, 0.5f, 20, 100, 1e6f, -300, 1e-9f, 3000};
        return some[below(10)];
    };
    size_t errors = 0;
    std::map<std::string, int> reasons;
    BackendEvents &input = world.screen.input();
    for (int round = 0; round < 400; ++round) {
        Peer peer(world);
        const uint32_t change = peer.transaction();
        std::vector<uint32_t> layers;
        std::vector<uint32_t> windows;
        std::vector<uint32_t> buffers;
        for (int i = 0; i < 4; ++i) {
            layers.push_back(peer.layer());
            buffers.push_back(peer.buffer(8, 8, 0xff00ff00 + random() % 255, argb));
        }
        std::vector<uint32_t> inner(layers.begin() + 1, layers.end());
        windows.push_back(peer.window(layers[0]));
        peer.seat();
        const auto one = [&](const std::vector<uint32_t> &from) {
            return below(400) == 0 ? below(12) : from[below(static_cast<uint32_t>(from.size()))];
        };
        for (int step = 0; step < 60; ++step) {
            switch (below(35)) {
            case 0:
                kdp::transaction::set_parent(peer.channel, change, below(40) ? one(inner) : one(layers), one(layers));
                break;
            case 1:
                kdp::transaction::set_order(peer.channel, change, one(layers), static_cast<int32_t>(random()));
                break;
            case 2:
            case 3:
                kdp::transaction::set_buffer(peer.channel, change, one(layers), below(4) ? one(buffers) : 0, 1 + below(3));
                break;
            case 4:
            case 5:
                kdp::transaction::set_size(peer.channel, change, one(layers), std::abs(number()) / 10, std::abs(number()) / 10);
                break;
            case 6:
                kdp::transaction::set_property(peer.channel, change, one(layers), 3 + below(8), below(30) ? 0.5f + below(2) / 2.0f : number());
                break;
            case 7:
            case 8:
                kdp::transaction::animate_spring(peer.channel, change, one(layers), 3 + below(2), 0.5f, 1 + below(3000), 0.1f + below(20) / 10.0f, number(), below(2), below(90000));
                break;
            case 9:
                kdp::transaction::animate_curve(peer.channel, change, one(layers), 5 + below(4), below(40), below(300000), 0.2f, 0, 0, 1, below(90000));
                break;
            case 10:
            case 11:
            case 12:
                kdp::transaction::commit(peer.channel, change, random());
                break;
            case 13:
                layers.push_back(peer.layer());
                windows.push_back(peer.window(layers.back(), 1 + below(2)));
                break;
            case 14:
                peer.talk();
                if (peer.count("configure")) {
                    kdp::window::ack_configure(peer.channel, peer.last("configure").object, peer.last("configure").a);
                }
                break;
            case 15:
                kdp::window::set_state(peer.channel, one(windows), below(2) ? 2 : below(2) ? 4 : 16, below(2));
                break;
            case 16:
                kdp::window::set_popup(peer.channel, one(windows), one(windows), below(2), number(), number(), 20, 20, 1 + below(3), 8, 0, 0, below(64), std::abs(number()), std::abs(number()));
                break;
            case 17:
                kdp::window::set_parent(peer.channel, one(windows), one(windows));
                break;
            case 18:
                kdp::window::begin_resize(peer.channel, one(windows), peer.last("press").a, 1 + below(2));
                break;
            case 19:
                kdp::window::begin_move(peer.channel, one(windows), peer.last("press").a);
                break;
            case 20:
                if (below(4) == 0) {
                    kdp::window::destroy(peer.channel, one(windows));
                } else {
                    layers.push_back(peer.layer());
                }
                break;
            case 21:
                if (below(4) == 0) {
                    kdp::layer::destroy(peer.channel, inner.back());
                    std::erase(layers, inner.back());
                    inner.pop_back();
                    inner.push_back(peer.layer());
                    layers.push_back(inner.back());
                } else {
                    kdp::transaction::set_clip(peer.channel, change, one(layers), below(2));
                }
                break;
            case 22:
                input.pointerPlaced(world.now, below(100) / 100.0f, below(100) / 100.0f);
                input.pointerButton(world.now, 0x110 + below(2), below(2));
                break;
            case 23:
                input.touchDown(world.now, static_cast<int32_t>(below(3)), below(100) / 100.0f, 0.5f);
                input.touchMoved(world.now, static_cast<int32_t>(below(3)), below(100) / 100.0f, 0.5f);
                input.touchUp(world.now, static_cast<int32_t>(below(3)));
                break;
            case 24:
                kdp::transaction::set_corners(peer.channel, change, one(layers), below(30), below(30), below(30), below(30));
                break;
            case 25: {
                std::vector<float> panes(4 * below(5));
                std::ranges::generate(panes, [&] { return std::abs(number()) / 10; });
                kdp::transaction::set_panes(peer.channel, change, one(layers), std::as_bytes(std::span(panes)));
                kdp::transaction::set_property(peer.channel, change, one(layers), 5, static_cast<float>(below(40)));
                break;
            }
            case 26:
                kdp::window::set_manner(peer.channel, one(windows), below(2) ? 5 : 7 + below(4), below(2));
                break;
            case 27:
                world.engine.desktop().showDesktop(below(2));
                world.engine.desktop().setIconPlace(below(20), below(20), Rect{0, 0, 10.0f + below(40), 10});
                break;
            case 28:
                world.engine.desktop().theatre().prepare("test", effects::Box(below(100), below(100), below(40), below(40)), nullptr);
                break;
            case 29:
                world.engine.desktop().theatre().ripple({1, 0, 0, 1});
                break;
            case 30:
                world.engine.desktop().magnify({1 + float(below(40)) / 4, static_cast<Nanoseconds>(below(200)) * 1000000, static_cast<effects::Follow>(below(4)), static_cast<LensPointer>(below(3)), 5});
                break;
            case 31:
                world.engine.desktop().setTone({below(2) ? std::optional(helpFor(static_cast<Weakness>(below(3)), 1)) : std::nullopt, below(2) == 1});
                break;
            case 32:
                world.engine.desktop().turnWindow(below(20), below(2));
                break;
            case 33:
                world.engine.desktop().watchShakes(below(3) ? std::optional(effects::Shaking{static_cast<Nanoseconds>(below(2000)) * 1000000, 1.0f + below(3), 1.0f + below(4), float(below(3))}) : std::nullopt);
                break;
            default:
                peer.talk();
                world.step();
                break;
            }
        }
        peer.talk();
        world.step();
        errors += peer.count("error");
        ++reasons[peer.reason];
    }
    for (const auto &[reason, times] : reasons) {
        std::cerr << times << " times: " << (reason.empty() ? "no mistake" : reason) << '\n';
    }
    CHECK(errors < 200);
    world.step();
    world.step();
    CHECK(world.engine.server().clients() == 0);
    acting.speed = 0;
    world.engine.desktop().showDesktop(false);
    world.engine.desktop().magnify({});
    world.engine.desktop().setTone({});
    world.engine.desktop().watchShakes(std::nullopt);
    input.pointerPlaced(world.now, 0.99f, 0.99f);
    Shown shown(world, 40, 40);
    world.step();
    CHECK(is(world, 80, 60, {255, 0, 0}));
    for (int i = 0; i < 600 && world.screen.waiting(); ++i) {
        world.step();
    }
    CHECK(!world.screen.waiting());
}

CHECK_MAIN

CASE("global grabs match XKB symbols, keep the keypad flag and keep captured releases off the seat")
{
    for (const char *layout : {"us", "ru", "ua"}) {
        World world({400, 300, 60000}, 1, {}, layout);
        Shown app(world);
        const uint32_t seat = app.peer.seat();
        app.peer.talk();

        int sockets[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, sockets) == 0);
        CHECK(world.engine.server().adopt(kdp::UniqueFd(sockets[0]), 1));
        auto shell = std::make_unique<Peer>(world, kdp::UniqueFd(sockets[1]));
        kdp::connection::hello(shell->channel, home, kdp::kdp_version, "shortcuts");
        const auto desk = shell->desk();
        const uint32_t table[][4] = {
            {1, 'W', 8, 10},
            {1, '!', 8, 11},
            {1, 0xffb1, 16, 12},
            {1, 0x1008ff13, 0, 13},
            {2, 0xffeb, 0, 14},
            {3, BTN_SIDE, 8, 15},
            {4, 2, 8, 16},
        };
        kdp::desk::set_shortcuts(shell->channel, desk, std::as_bytes(std::span(table)));
        shell->talk();
        CHECK(shell->open);

        BackendEvents &input = world.screen.input();
        const auto press = [&](uint32_t key) { input.keyChanged(world.now, key, true); };
        const auto release = [&](uint32_t key) { input.keyChanged(world.now, key, false); };
        const auto tap = [&](uint32_t key) { press(key); release(key); };
        const auto seen = [&](uint32_t token, uint32_t phase) {
            shell->talk();
            CHECK(shell->last("shortcut").a == token && shell->last("shortcut").b == phase);
        };
        const auto events = [&] {
            shell->talk();
            return shell->count("shortcut");
        };
        const auto programKeys = [&] {
            app.peer.talk();
            return app.peer.count("key down") + app.peer.count("key up");
        };
        press(KEY_LEFTMETA);
        CHECK(events() == 0);
        press(KEY_W);
        seen(10, 1);
        CHECK(programKeys() == 1);
        release(KEY_W);
        seen(10, 0);
        release(KEY_LEFTMETA);
        CHECK(programKeys() == 2 && events() == 2);

        press(KEY_LEFTMETA);
        press(KEY_LEFTSHIFT);
        press(KEY_1);
        seen(11, 1);
        release(KEY_1);
        seen(11, 0);
        release(KEY_LEFTSHIFT);
        release(KEY_LEFTMETA);
        CHECK(programKeys() == 6 && events() == 4);

        tap(KEY_NUMLOCK);
        press(KEY_KP1);
        seen(12, 1);
        release(KEY_KP1);
        seen(12, 0);
        tap(KEY_1);
        CHECK(programKeys() == 10 && events() == 6);

        tap(KEY_LEFTMETA);
        seen(14, 0);
        CHECK(events() == 8 && programKeys() == 10);
        press(KEY_LEFTMETA);
        tap(KEY_Q);
        release(KEY_LEFTMETA);
        CHECK(events() == 8 && programKeys() == 14);
        press(KEY_LEFTMETA);
        press(KEY_RIGHTMETA);
        release(KEY_RIGHTMETA);
        release(KEY_LEFTMETA);
        CHECK(events() == 8);
        press(KEY_LEFTMETA);
        input.pointerButton(world.now, BTN_SIDE, true);
        seen(15, 1);
        input.pointerButton(world.now, BTN_SIDE, false);
        seen(15, 0);
        release(KEY_LEFTMETA);
        CHECK(events() == 10);
        press(KEY_LEFTMETA);
        input.pointerAxis(world.now, false, 15, 120, AxisSource::Wheel);
        seen(16, 0);
        release(KEY_LEFTMETA);
        CHECK(events() == 12);
        app.peer.talk();
        CHECK(app.peer.count("press") == 0 && app.peer.count("axis") == 0);

        kdp::seat::set_shortcuts_inhibited(app.peer.channel, seat, app.root, 1);
        const size_t before = programKeys();
        press(KEY_LEFTMETA);
        tap(KEY_W);
        release(KEY_LEFTMETA);
        tap(KEY_LEFTMETA);
        CHECK(events() == 12 && programKeys() == before + 6);
        kdp::seat::set_shortcuts_inhibited(app.peer.channel, seat, app.root, 0);
        app.peer.talk();

        press(KEY_VOLUMEUP);
        seen(13, 1);
        if (std::string_view(layout) == "us") {
            const auto deadline = monotonicNow() + 2000000000;
            while (shell->last("shortcut").b != 2 && monotonicNow() < deadline) {
                world.loop.turn(100000000);
                shell->talk();
            }
            seen(13, 2);
        }
        const size_t held = programKeys();
        shell.reset();
        world.settle();
        release(KEY_VOLUMEUP);
        CHECK(programKeys() == held);
        tap(KEY_VOLUMEUP);
        CHECK(programKeys() == held + 2);
    }
}

CASE("startup keyboard settings and desk layout selection reach the focused seat")
{
    Directory config;
    std::ofstream(config.path + "/kxkbrc") << "[Layout]\nUse=true\nModel=pc104\nLayoutList=us,de\nVariantList=,nodeadkeys\n";
    std::ofstream(config.path + "/kcminputrc") << "[Keyboard]\nRepeatDelay=430\nRepeatRate=40\nNumLock=0\n";
    const char *oldConfig = std::getenv("XDG_CONFIG_HOME");
    const auto previous = oldConfig ? std::optional<std::string>(oldConfig) : std::nullopt;
    CHECK(setenv("XDG_CONFIG_HOME", config.path.c_str(), 1) == 0);
    World world;
    if (previous) {
        CHECK(setenv("XDG_CONFIG_HOME", previous->c_str(), 1) == 0);
    } else {
        CHECK(unsetenv("XDG_CONFIG_HOME") == 0);
    }

    Shown shown(world);
    shown.peer.seat();
    shown.peer.talk();
    CHECK(shown.peer.last("repeat").a == 430000 && shown.peer.last("repeat").b == 25000);
    CHECK(shown.peer.last("modifiers").b != 0 && shown.peer.last("modifiers").time == 0);

    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) == 0);
    CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), 1));
    Peer desk(world, kdp::UniqueFd(pair[1]));
    kdp::connection::hello(desk.channel, home, kdp::kdp_version, "layout controller");
    const auto seat = desk.seat();
    desk.talk();
    CHECK(desk.last("layouts").a == 0 && desk.layoutNames.find("English (US)\nGerman") == 0);
    kdp::seat::set_layout(desk.channel, seat, 1);
    desk.talk();
    shown.peer.talk();
    CHECK(desk.last("layouts").a == 1 && shown.peer.last("modifiers").time == 1);
    CHECK(shown.peer.last("modifiers").b != 0);
    const auto changes = desk.count("layouts");
    kdp::seat::set_layout(desk.channel, seat, 5);
    desk.talk();
    CHECK(desk.count("layouts") == changes);
    world.screen.input().keyChanged(world.now, KEY_NUMLOCK, true);
    world.screen.input().keyChanged(world.now, KEY_NUMLOCK, false);
    shown.peer.talk();
    CHECK(shown.peer.last("modifiers").b == 0 && shown.peer.last("modifiers").time == 1);
}

CASE("input helper settings follow atomic replacement while keeping pressed inputs balanced")
{
    Directory config;
    const char *oldConfig = std::getenv("XDG_CONFIG_HOME");
    const auto previous = oldConfig ? std::optional<std::string>(oldConfig) : std::nullopt;
    CHECK(setenv("XDG_CONFIG_HOME", config.path.c_str(), 1) == 0);
    const auto access = config.path + "/kaccessrc";
    const auto bind = config.path + "/kcminputrc";
    const auto replace = [&](const std::string &path, std::string_view value) {
        std::ofstream(path + ".tmp") << value;
        CHECK(rename((path + ".tmp").c_str(), path.c_str()) == 0);
    };
    World world;
    Shown shown(world);
    auto &peer = shown.peer;
    peer.seat();
    peer.talk();
    auto &input = world.screen.input();
    const auto tap = [&](uint32_t code) {
        input.keyChanged(world.now, code, true);
        input.keyChanged(world.now, code, false);
        peer.talk();
    };
    replace(access, "[Keyboard]\nStickyKeys=true\nStickyKeysLatch=true\nBounceKeys=true\nBounceKeysDelay=100\n");
    world.settle();
    tap(KEY_LEFTSHIFT);
    const uint32_t shift = peer.last("modifiers").latched;
    CHECK(shift && !peer.last("modifiers").a && !peer.last("modifiers").b);
    tap(KEY_A);
    CHECK(peer.last("modifiers").latched == 0);
    const size_t presses = peer.count("key down");
    const size_t releases = peer.count("key up");
    tap(KEY_A);
    CHECK(peer.count("key down") == presses && peer.count("key up") == releases);
    world.now += 100000000;
    tap(KEY_A);
    CHECK(peer.count("key down") == presses + 1 && peer.count("key up") == releases + 1);

    tap(KEY_LEFTSHIFT);
    world.now += 100000000;
    tap(KEY_LEFTSHIFT);
    CHECK(peer.last("modifiers").b == shift && peer.last("modifiers").latched == 0);
    tap(KEY_B);
    CHECK(peer.last("modifiers").b == shift);
    world.now += 100000000;
    tap(KEY_LEFTSHIFT);
    CHECK(peer.last("modifiers").b == 0 && peer.last("modifiers").latched == 0);

    replace(bind, "[ButtonRebinds][Mouse]\nBackButton=Key,Ctrl+F5\nForwardButton=Key,Meta\n[ButtonRebinds][Tablet][Test Pad]\n2=Key,F6\n"
                  "[ButtonRebinds][TabletTool][Test Pen]\n331=Key,F7\n");
    world.settle();
    input.pointerButton(world.now, BTN_SIDE, true);
    peer.talk();
    CHECK(peer.last("key down").a == KEY_F5);
    CHECK(peer.last("modifiers").a != 0);
    input.pointerButton(world.now, BTN_EXTRA, true);
    peer.talk();
    CHECK(peer.last("key down").a == KEY_LEFTMETA);
    input.pointerButton(world.now, BTN_EXTRA, false);
    peer.talk();
    CHECK(peer.last("key up").a == KEY_LEFTMETA);
    const auto mousePresses = peer.count("press");
    replace(bind, "[ButtonRebinds][Mouse]\nBackButton=Disabled\n[ButtonRebinds][Tablet][Test Pad]\n2=Key,F6\n"
                  "[ButtonRebinds][TabletTool][Test Pen]\n331=Key,F7\n");
    world.settle();
    input.pointerButton(world.now, BTN_SIDE, false);
    peer.talk();
    CHECK(peer.last("key up").a == KEY_LEFTCTRL && peer.last("modifiers").a == 0);
    const auto mouseKeys = peer.count("key down");
    input.pointerButton(world.now, BTN_SIDE, true);
    input.pointerButton(world.now, BTN_SIDE, false);
    peer.talk();
    CHECK(peer.count("press") == mousePresses && peer.count("key down") == mouseKeys);

    auto &devices = static_cast<SeatActivity &>(world.engine);
    devices.tabletDevice({.id = 1, .group = 1, .kind = TabletPadDevice, .buttons = 3, .name = "Test Pad"});
    devices.tabletDevice({.id = 2, .group = 1, .kind = TabletPenDevice, .name = "Test Pen"});
    devices.tabletTool({.id = 1, .device = 2, .type = 1});
    devices.tabletInput({.time = world.now, .device = 1, .phase = TabletPhase::PadButton, .code = 2, .pressed = true});
    peer.talk();
    CHECK(peer.last("key down").a == KEY_F6);
    devices.tabletRemoved(1);
    peer.talk();
    CHECK(peer.last("key up").a == KEY_F6);
    devices.tabletInput({.time = world.now, .device = 2, .tool = 1, .phase = TabletPhase::ProximityIn, .point = {0.5f, 0.5f}});
    devices.tabletInput({.time = world.now, .device = 2, .tool = 1, .phase = TabletPhase::Button, .point = {0.5f, 0.5f}, .code = BTN_STYLUS, .pressed = true});
    devices.tabletInput({.time = world.now, .device = 2, .tool = 1, .phase = TabletPhase::ProximityOut});
    peer.talk();
    CHECK(peer.last("key down").a == KEY_F7 && peer.last("key up").a == KEY_F7);

    CHECK(unlink(access.c_str()) == 0);
    CHECK(unlink(bind.c_str()) == 0);
    world.settle();
    tap(KEY_LEFTSHIFT);
    CHECK(peer.last("modifiers").latched == 0 && peer.last("modifiers").b == 0);
    const auto unfiltered = peer.count("key down");
    tap(KEY_A);
    tap(KEY_A);
    CHECK(peer.count("key down") == unfiltered + 2);
    input.pointerButton(world.now, BTN_SIDE, true);
    input.pointerButton(world.now, BTN_SIDE, false);
    peer.talk();
    CHECK(peer.count("press") == mousePresses + 1);
    if (previous) {
        CHECK(setenv("XDG_CONFIG_HOME", previous->c_str(), 1) == 0);
    } else {
        CHECK(unsetenv("XDG_CONFIG_HOME") == 0);
    }
}

CASE("a bell names the window it is rung from")
{
    World world;
    Trusted desk(world), bridge(world, 2);
    desk.peer.desk();
    bridge.peer.desk();
    Shown below(world);
    const WindowId first = newest(world);
    Shown above(world);
    const WindowId second = newest(world);
    const auto rings = [&](Peer &peer, uint32_t layer) {
        desk.peer.talk();
        const size_t before = desk.peer.count("rung");
        kdp::connection::ring(peer.channel, home, layer);
        peer.talk();
        desk.peer.talk();
        return desk.peer.count("rung") == before ? 0 : desk.peer.last("rung").a;
    };
    CHECK(rings(below.peer, below.root) == first);
    CHECK(rings(above.peer, above.root) == second);
    CHECK(rings(above.peer, 0) == second);
    CHECK(rings(below.peer, 0) == 0);
    const uint32_t child = below.peer.layer(), loose = below.peer.layer();
    kdp::transaction::set_parent(below.peer.channel, below.change, child, below.root);
    kdp::transaction::commit(below.peer.channel, below.change, 2);
    below.peer.talk();
    CHECK(rings(below.peer, child) == first);
    CHECK(rings(below.peer, loose) == 0);
    world.engine.desktop().activate(first);
    CHECK(rings(below.peer, 0) == first);
    bridge.peer.talk();
    CHECK(bridge.peer.count("rung") == 0);
    CHECK(rings(below.peer, below.window) == 0);
    CHECK(below.peer.open);
}

CASE("a picture waits for its fence, and the end of its use is told by number")
{
    World world;
    Trusted trusted(world);
    Peer &peer = trusted.peer;
    const uint32_t root = peer.layer(), window = peer.window(root), change = peer.transaction();
    const uint32_t red = peer.buffer(200, 100, 0xffff0000), blue = peer.buffer(200, 100, 0xff0000ff);
    peer.talk();
    peer.answer(window);
    const auto show = [&](uint32_t buffer, int fence, uint32_t number, uint32_t serial) {
        kdp::transaction::set_buffer(peer.channel, change, root, buffer, 1);
        if (fence >= 0) {
            kdp::transaction::set_ready(peer.channel, change, root, kdp::UniqueFd(fcntl(fence, F_DUPFD_CLOEXEC, 0)), number);
        }
        kdp::transaction::commit(peer.channel, change, serial);
        peer.talk();
        world.rest();
        peer.talk();
    };
    const auto event = [] { return kdp::UniqueFd(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)); };
    show(red, -1, 0, 1);
    const Rect place = *world.engine.desktop().place(newest(world));
    const int x = static_cast<int>(place.x) + 20, y = static_cast<int>(place.y) + 20;
    CHECK(is(world, x, y, {255, 0, 0}));

    const kdp::UniqueFd first = event(), second = event();
    show(blue, first.get(), 7, 2);
    show(red, second.get(), 8, 3);
    CHECK(is(world, x, y, {255, 0, 0}) && peer.last("drawn").a == 1 && peer.count("unused") == 0);
    CHECK(eventfd_write(second.get(), 1) == 0);
    world.loop.turn(0);
    world.rest();
    peer.talk();
    CHECK(peer.last("drawn").a == 1);
    CHECK(eventfd_write(first.get(), 1) == 0);
    world.loop.turn(0);
    world.rest();
    peer.talk();
    CHECK(is(world, x, y, {255, 0, 0}) && peer.last("drawn").a == 3);
    CHECK(peer.count("unused") == 1 && peer.last("unused").a == 7 && peer.last("unused").object == change);

    kdp::buffer::destroy(peer.channel, red);
    show(blue, -1, 0, 4);
    CHECK(is(world, x, y, {0, 0, 255}));
    CHECK(peer.count("unused") == 2 && peer.last("unused").a == 8);

    const kdp::UniqueFd never = event();
    show(blue, never.get(), 9, 5);
    kdp::window::destroy(peer.channel, window);
    kdp::layer::destroy(peer.channel, root);
    peer.talk();
    CHECK(peer.open);
    CHECK(peer.count("unused") == 3);
    CHECK(peer.last("unused").a == 9);

    kdp::allowManyFiles();
    for (const uint32_t code : {5u, 55u, 8u, 88u, 7u}) {
        Trusted other(world);
        Peer &bad = other.peer;
        const uint32_t layer = bad.layer(), transaction = bad.transaction(), buffer = bad.buffer(8, 8, 0xffff0000);
        const auto ready = [&](kdp::UniqueFd fence, uint32_t number) { kdp::transaction::set_ready(bad.channel, transaction, layer, std::move(fence), number); };
        if (code != 8) {
            kdp::transaction::set_buffer(bad.channel, transaction, layer, buffer, 1);
        }
        if (code == 5) {
            ready(kdp::UniqueFd(memfd_create("no fence", MFD_CLOEXEC)), 1);
        } else if (code == 55) {
            ready(event(), 0);
        } else if (code == 8) {
            ready(event(), 1);
        } else if (code == 88) {
            ready(event(), 1);
            ready(event(), 2);
        } else {
            for (uint32_t i = 1; i <= 1025; ++i) {
                kdp::transaction::set_buffer(bad.channel, transaction, layer, buffer, 1);
                ready(event(), i);
                if (i % 32 == 0) {
                    bad.talk();
                    CHECK(bad.open);
                }
            }
        }
        bad.talk();
        CHECK(!bad.open && bad.last("error").a == code % 10);
    }
}

CASE("a window is flooded with one colour, and only it")
{
    World world;
    Trusted trusted(world);
    const uint32_t desk = trusted.peer.desk();
    Shown green(world, 200, 100, {0, 1, 0, 1});
    const WindowId window = newest(world);
    const Rect place = *world.engine.desktop().place(window);
    const int x = static_cast<int>(place.x) + 20, y = static_cast<int>(place.y) + 20;
    const auto flood = [&](uint32_t on, float red, float greenShare, float blue) {
        kdp::desk::flood_window(trusted.peer.channel, desk, window, on, red, greenShare, blue);
        trusted.peer.talk();
        world.rest();
    };
    CHECK(is(world, x, y, {0, 255, 0}));
    const auto outside = world.screen.pixel(static_cast<int>(place.x) - 5, y);
    flood(1, 1, 0, 0.5f);
    CHECK(is(world, x, y, {255, 0, 128}));
    CHECK(world.screen.pixel(static_cast<int>(place.x) - 5, y) == outside);
    green.peer.colored(green.change, green.root, 200, 100, {0, 0, 1, 1});
    kdp::transaction::commit(green.peer.channel, green.change, 2);
    green.peer.talk();
    world.rest();
    CHECK(is(world, x, y, {255, 0, 128}));
    flood(0, 0, 0, 0);
    CHECK(is(world, x, y, {0, 0, 255}));
    kdp::desk::flood_window(trusted.peer.channel, desk, 12345, 1, 1, 1, 1);
    trusted.peer.talk();
    CHECK(trusted.peer.open);
    for (const auto &[on, red, code, roles] : {std::tuple{2u, 1.0f, 5u, 1u}, std::tuple{1u, 1.1f, 5u, 1u}, std::tuple{1u, -0.1f, 5u, 1u}, std::tuple{1u, 1.0f, 6u, 2u}}) {
        Trusted other(world, roles);
        kdp::desk::flood_window(other.peer.channel, other.peer.desk(), window, on, red, 0, 0);
        other.peer.talk();
        CHECK(other.peer.last("error").a == code && !other.peer.open);
    }
}

CASE("the pointer lies apart from the picture and looks the same as when it is drawn")
{
    for (const auto &[room, rides] : {std::pair{64, false}, std::pair{64, true}, std::pair{0, false}}) {
        World world({400, 300, 60000, {}, {}, false, room, rides});
        Trusted trusted(world);
        Peer &peer = trusted.peer;
        const uint32_t desk = peer.desk();
        Shown white(world, 300, 200, {1, 1, 1, 1});
        auto &input = world.screen.input();
        const auto rest = [&] {
            for (int i = 0; i < 80 && world.step(); ++i) { }
        };
        const auto dark = [&](int x, int y) {
            int count = 0;
            for (int row = y; row < y + 24; ++row) {
                for (int column = x; column < x + 16; ++column) {
                    count += world.screen.pixel(column, row)[1] < 128;
                }
            }
            return count;
        };
        input.pointerPlaced(world.now, 0.5f, 0.5f);
        rest();
        CHECK(world.screen.pointerApart() == (room > 0));
        const int whole = dark(200, 150);
        CHECK(whole > 40 && dark(230, 170) == 0);
        const auto drawn = world.screen.picturePixel(204, 158);
        CHECK((drawn == std::array<uint8_t, 4>{255, 255, 255, 255}) == (room > 0));

        input.pointerPlaced(world.now, 230.0f / 400, 170.0f / 300);
        if (room && !rides) {
            CHECK(dark(200, 146) == 0 && dark(230, 170) == whole);
        } else {
            CHECK(dark(200, 150) == whole && dark(230, 170) == 0);
        }
        rest();
        CHECK(dark(200, 146) == 0 && dark(230, 170) == whole);

        kdp::desk::set_tone(peer.channel, desk, {}, 1);
        peer.talk();
        rest();
        CHECK(!world.screen.pointerApart());
        kdp::desk::set_tone(peer.channel, desk, {}, 0);
        peer.talk();
        rest();
        CHECK(world.screen.pointerApart() == (room > 0) && dark(230, 170) == whole);
        kdp::desk::magnify(peer.channel, desk, 2, 100, 0, 0, 15);
        peer.talk();
        rest();
        CHECK(!world.screen.pointerApart());
        CHECK(peer.count("error") == 0);
    }
}

CASE("a pointer that rides with the frames moves once a frame")
{
    World world({400, 300, 60000, {}, {}, false, 64, true});
    Shown white(world, 300, 200, {1, 1, 1, 1});
    auto &input = world.screen.input();
    input.pointerPlaced(world.now, 0.5f, 0.5f);
    for (int i = 0; i < 80 && world.step(); ++i) { }
    const auto dark = [&world](int x, int y) {
        int count = 0;
        for (int row = y; row < y + 24; ++row) {
            for (int column = x; column < x + 16; ++column) {
                count += world.screen.pixel(column, row)[1] < 128;
            }
        }
        return count;
    };
    const int whole = dark(200, 150);
    CHECK(whole > 40);
    input.pointerPlaced(world.now, 210.0f / 400, 0.5f);
    world.settle();
    CHECK(world.screen.waiting());
    for (const float place : {220.0f, 230.0f, 240.0f}) {
        input.pointerPlaced(world.now, place / 400, 0.5f);
        CHECK(dark(200, 150) == whole);
    }
    world.step();
    CHECK(dark(210, 150) == whole);
    world.step();
    CHECK(dark(240, 150) == whole && dark(200, 150) == 0);
    for (int i = 0; i < 4; ++i) {
        world.step();
    }
    CHECK(!world.screen.waiting());
    input.pointerPlaced(world.now, 2, 2);
    input.pointerPlaced(world.now, 0.5f, 0.5f);
    for (int i = 0; i < 80 && world.step(); ++i) { }
    CHECK(dark(200, 150) == whole);
}

CASE("nothing is shown again while nothing changes, but who waits for a frame gets it")
{
    World world;
    Shown program(world);
    const auto rest = [&] {
        for (int i = 0; i < 80 && world.step(); ++i) { }
    };
    auto &input = world.screen.input();
    input.pointerPlaced(world.now, 0.9f, 0.9f);
    rest();
    for (int i = 0; i < 5; ++i) {
        input.pointerPlaced(world.now, 0.9f, 0.8f - 0.05f * static_cast<float>(i));
        CHECK(!world.step());
    }
    int over = 0;
    for (int y = 180; y < 204; ++y) {
        for (int x = 360; x < 376; ++x) {
            over += world.screen.pixel(x, y) != world.screen.picturePixel(x, y);
        }
    }
    CHECK(over > 20);
    Peer &peer = program.peer;
    const size_t before = peer.count("presented");
    kdp::transaction::commit(peer.channel, program.change, 77);
    peer.talk();
    CHECK(world.step());
    peer.talk();
    CHECK(peer.count("presented") == before + 1);
    for (const float red : {0.2f, 0.4f, 0.6f}) {
        input.pointerPlaced(world.now, 0.9f, 0.5f + red / 5);
        world.step();
        kdp::transaction::set_color(peer.channel, program.change, program.root, red, 0, 0, 1);
        kdp::transaction::commit(peer.channel, program.change, 78);
        peer.talk();
        rest();
        CHECK(is(world, 110, 110, {static_cast<int>(std::lround(red * 255)), 0, 0}));
    }
}

CASE("of a buffer that says what has changed only that is drawn and read")
{
    World world;
    Shown program(world, 100, 80);
    world.rest();
    const Rect place = *world.engine.desktop().place(newest(world));
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    Peer &peer = program.peer;
    uint32_t serial = 1;
    const auto put = [&](uint32_t color, std::optional<std::vector<std::array<int32_t, 4>>> parts) {
        kdp::transaction::set_buffer(peer.channel, program.change, program.root, peer.buffer(100, 80, color), 1);
        if (parts) {
            kdp::transaction::set_changed(peer.channel, program.change, program.root, std::as_bytes(std::span(*parts)));
        }
        kdp::transaction::commit(peer.channel, program.change, ++serial);
    };
    put(0xff0000, std::vector<std::array<int32_t, 4>>{{0, 0, 1, 1}});
    peer.talk();
    world.rest();
    CHECK(is(world, x + 20, y + 60, {255, 0, 0}));
    put(0x00ff00, std::vector<std::array<int32_t, 4>>{{10, 20, 30, 10}, {-5, 70, 20, 1000}});
    peer.talk();
    world.rest();
    CHECK(is(world, x + 10, y + 20, {0, 255, 0}) && is(world, x + 39, y + 29, {0, 255, 0}) && is(world, x + 14, y + 79, {0, 255, 0}));
    CHECK(is(world, x + 9, y + 20, {255, 0, 0}) && is(world, x + 40, y + 29, {255, 0, 0}) && is(world, x + 15, y + 79, {255, 0, 0}) && is(world, x + 10, y + 30, {255, 0, 0}));
    put(0x0000ff, std::vector<std::array<int32_t, 4>>{{60, 0, 10, 10}});
    put(0xffffff, std::vector<std::array<int32_t, 4>>{{80, 0, 10, 10}});
    peer.talk();
    world.rest();
    CHECK(is(world, x + 65, y + 5, {255, 255, 255}) && is(world, x + 85, y + 5, {255, 255, 255}) && is(world, x + 75, y + 5, {255, 0, 0}) && is(world, x + 20, y + 25, {0, 255, 0}));
    put(0x0000ff, std::vector<std::array<int32_t, 4>>{});
    peer.talk();
    world.rest();
    CHECK(is(world, x + 65, y + 5, {255, 255, 255}) && is(world, x + 75, y + 5, {255, 0, 0}));
    put(0x0000ff, std::nullopt);
    peer.talk();
    world.rest();
    CHECK(is(world, x + 65, y + 5, {0, 0, 255}) && is(world, x + 75, y + 5, {0, 0, 255}));
    kdp::transaction::set_buffer(peer.channel, program.change, program.root, 0, 1);
    kdp::transaction::commit(peer.channel, program.change, ++serial);
    peer.talk();
    peer.talk();
    world.rest();
    put(0x00ffff, std::vector<std::array<int32_t, 4>>{{0, 0, 1, 1}});
    peer.talk();
    world.rest();
    CHECK(is(world, x + 75, y + 5, {0, 255, 255}));
    CHECK(peer.count("error") == 0);
}

CASE("the screen shows what a picture of the desktop drawn anew shows, whatever has changed")
{
    constexpr int width = 400;
    constexpr int height = 300;
    World world;
    Trusted trusted(world, 4);
    Peer &peer = trusted.peer;
    const uint32_t camera = peer.capture();
    kdp::UniqueFd memory(memfd_create("shot", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    CHECK(ftruncate(memory.get(), width * height * 4) == 0);
    fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK);
    const std::string path = world.directory.path + "/screen.pam";
    const auto shown = [&] {
        CHECK(world.screen.save(path));
        std::ifstream file(path, std::ios::binary);
        std::string line;
        while (std::getline(file, line) && line != "ENDHDR") { }
        std::vector<uint8_t> pixels(size_t(width) * height * 4);
        file.read(reinterpret_cast<char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
        CHECK(file.gcount() == static_cast<std::streamsize>(pixels.size()));
        return pixels;
    };
    uint32_t number = 0;
    const auto anew = [&] {
        kdp::capture::area(peer.channel, camera, ++number, kdp::UniqueFd(fcntl(memory.get(), F_DUPFD_CLOEXEC, 0)), width, height, width * 4, 0, 0, 1, 1);
        peer.talk();
        for (int i = 0; i < 200 && peer.last("captured").a != number; ++i) {
            world.loop.turn(5);
            peer.talk();
        }
        CHECK(peer.last("captured").a == number);
        std::vector<uint8_t> pixels(size_t(width) * height * 4);
        CHECK(pread(memory.get(), pixels.data(), pixels.size(), 0) == static_cast<ssize_t>(pixels.size()));
        return pixels;
    };
    const auto differing = [&] {
        const std::vector<uint8_t> screen = shown();
        const std::vector<uint8_t> whole = anew();
        int count = 0;
        for (size_t at = 0; at < screen.size(); at += 4) {
            const auto far = [&](size_t mine, size_t other) {
                return std::abs(screen[at + mine] - whole[at + other]) > 1;
            };
            count += far(0, 2) || far(1, 1) || far(2, 0);
        }
        return count;
    };
    std::mt19937 random(5);
    const auto below = [&random](int limit) {
        return static_cast<int>(random() % static_cast<unsigned>(limit));
    };
    struct Program {
        Program(World &world, float across, float along, Color color)
            : shown(world, across, along, color)
            , pane(shown.peer.layer())
        {
            kdp::transaction::set_parent(shown.peer.channel, shown.change, pane, shown.root);
            shown.peer.colored(shown.change, pane, 40, 30, {0.2f, 0.9f, 0.4f, 0.6f});
            kdp::transaction::commit(shown.peer.channel, shown.change, 2);
            shown.peer.talk();
        }
        Shown shown;
        uint32_t pane;
    };
    std::vector<std::unique_ptr<Program>> programs;
    uint32_t serial = 10;
    int halves = 0;
    for (int turn = 0; turn < 90; ++turn) {
        const int what = below(8);
        if (programs.empty() || (what == 0 && programs.size() < 4)) {
            programs.push_back(std::make_unique<Program>(world, float(80 + below(160)), float(60 + below(120)), Color{float(below(2)), 0.5f, float(below(2)), 1}));
        } else if (what == 1 && programs.size() > 1) {
            programs.erase(programs.begin() + below(static_cast<int>(programs.size())));
        } else if (what < 4) {
            world.screen.input().pointerPlaced(world.now, float(below(width)) / width, float(below(height)) / height);
            if (what == 3) {
                world.screen.input().pointerButton(world.now, BTN_LEFT, true);
                world.screen.input().pointerButton(world.now, BTN_LEFT, false);
            }
        } else {
            Program &program = *programs[size_t(below(static_cast<int>(programs.size())))];
            Peer &owner = program.shown.peer;
            const uint32_t change = program.shown.change;
            if (what == 4) {
                kdp::transaction::set_property(owner.channel, change, program.pane, 1, float(below(150)));
                kdp::transaction::set_property(owner.channel, change, program.pane, 2, float(below(100)));
            } else if (what == 5) {
                kdp::transaction::animate_spring(owner.channel, change, program.pane, 1, float(below(150)), 800, 1, 0, 0, 0);
            } else if (what == 6) {
                kdp::transaction::set_property(owner.channel, change, program.pane, 5, float(below(3) * 10));
            } else {
                const auto wide = static_cast<uint32_t>(10 + below(60));
                const auto high = static_cast<uint32_t>(10 + below(60));
                const uint32_t color = random() | 0xff000000;
                const bool halved = below(3) > 0;
                const uint32_t buffer = owner.buffer(wide, high, color, halved ? argb : xrgb, halved ? wide / 2 : wide);
                kdp::transaction::set_buffer(owner.channel, change, program.pane, buffer, 1);
                kdp::transaction::set_color(owner.channel, change, program.pane, 0, 0, 0, 0);
                const std::array<int32_t, 4> solid{0, 0, static_cast<int32_t>(wide / 2), static_cast<int32_t>(high)};
                kdp::transaction::set_opaque(owner.channel, change, program.pane, halved ? std::as_bytes(std::span(solid)) : std::span<const std::byte>{});
                halves += halved;
            }
            kdp::transaction::commit(owner.channel, change, ++serial);
            owner.talk();
        }
        for (int i = 0; i < 120 && world.step(); ++i) { }
        if (const int count = differing()) {
            check::fail(__FILE__, __LINE__, std::to_string(count) + " pixels are old after turn " + std::to_string(turn) + ", change " + std::to_string(what));
            break;
        }
    }
    CHECK(serial > 40 && number == 90 && halves > 2);
}
