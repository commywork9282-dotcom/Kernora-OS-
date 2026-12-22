// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../support/check.h"
#include "bridge.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"
#include "x11/server.h"

#include <source_location>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <linux/input-event-codes.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <xcb/xcb.h>

namespace
{
using namespace std::chrono_literals;

struct Directory {
    Directory()
    {
        std::string pattern("/tmp/kdp-x11-XXXXXX");
        CHECK(mkdtemp(pattern.data()));
        path = std::move(pattern);
        CHECK(setenv("XDG_RUNTIME_DIR", path.c_str(), 1) == 0);
        CHECK(setenv("XWAYLAND_NO_GLAMOR", "1", 1) == 0);
    }
    ~Directory()
    {
        std::filesystem::remove_all(path);
    }
    std::string path;
};

struct Watch : kdengine::DeskWatcher {
    void windowChanged(kdengine::WindowId id, const kdengine::WindowInfo *, const kdengine::WindowInfo &info) override
    {
        windows.insert_or_assign(id, info);
    }
    void windowClosed(kdengine::WindowId id) override { windows.erase(id); }
    void stackChanged(const std::vector<kdengine::WindowId> &now) override { stack = now; }
    void desktopShown(bool) override {}

    kdengine::WindowId title(std::string_view title) const
    {
        for (const auto &[id, info] : windows) {
            if (info.title == title) {
                return id;
            }
        }
        return 0;
    }

    std::map<kdengine::WindowId, kdengine::WindowInfo> windows;
    std::vector<kdengine::WindowId> stack;
};

struct World {
    World()
        : engine(loop, screen, {directory.path, {"evdev", "pc105", "us", "", ""}, 1.5f, {0, 0, 0, 1}, [this] { return time; }})
    {
        CHECK(engine.start());
        engine.desktop().watch(watch);
        int pair[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
        CHECK(engine.server().adopt(kdp::UniqueFd(pair[0]), 3));
        CHECK(quit);
        worker = std::thread([this, socket = kdp::UniqueFd(pair[1])]() mutable {
            tid = gettid();
            auto engineClient = kdp::Display::use(std::move(socket), "x11-world");
            CHECK(engineClient);
            bridge::Bridge bridge(std::move(engineClient));
            CHECK(bridge.start("wayland-x11-test"));
            const auto &reserved = bridge.xwayland().display();
            display = reserved.name();
            authority = reserved.authority();
            wl_event_source *stop = wl_event_loop_add_fd(bridge.loop(), quit.get(), WL_EVENT_READABLE, [](int, uint32_t, void *data) {
                static_cast<bridge::Bridge *>(data)->stop(0);
                return 0;
            }, &bridge);
            CHECK(stop);
            ready = true;
            CHECK(bridge.run() == 0);
            wl_event_source_remove(stop);
        });
        until([&] { return ready.load(); });
        CHECK(setenv("DISPLAY", display.c_str(), 1) == 0);
        CHECK(setenv("XAUTHORITY", authority.c_str(), 1) == 0);
        struct stat info {};
        CHECK(stat(authority.c_str(), &info) == 0 && (info.st_mode & 0777) == 0600);
        CHECK(child() == 0);
    }
    ~World()
    {
        CHECK(eventfd_write(quit.get(), 1) == 0);
        worker.join();
        CHECK(!std::filesystem::exists(authority));
        CHECK(!std::filesystem::exists("/tmp/.X" + display.substr(1) + "-lock"));
        CHECK(!std::filesystem::exists("/tmp/.X11-unix/X" + display.substr(1)));
        engine.desktop().unwatch(watch);
    }

    pid_t child() const
    {
        std::ifstream file("/proc/self/task/" + std::to_string(tid) + "/children");
        pid_t pid = 0;
        file >> pid;
        return pid;
    }

    void until(const std::function<bool()> &condition, const std::source_location &location = std::source_location::current())
    {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!condition()) {
            if (std::chrono::steady_clock::now() >= deadline) {
                std::fprintf(stderr, "%s:%u: timed out waiting for Xwayland\n", location.file_name(), location.line());
                std::exit(1);
            }
            turn();
            std::this_thread::sleep_for(1ms);
        }
    }
    void turn()
    {
        loop.turn(0);
        if (screen.waiting()) {
            time += 16666667;
            screen.show(time);
            loop.turn(0);
        }
    }

    Directory directory;
    kdengine::Nanoseconds time = 5'000'000'000;
    kdengine::Loop loop;
    kdengine::Headless screen{{300, 210, 60000}, kdengine::Headless::Clock::Stepped};
    kdengine::Engine engine;
    Watch watch;
    std::string display;
    std::string authority;
    kdp::UniqueFd quit{eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)};
    std::thread worker;
    std::atomic<bool> ready{false};
    pid_t tid = 0;
};

template<typename T>
using Reply = std::unique_ptr<T, decltype(&free)>;

struct X {
    explicit X(World &owner)
        : world(owner), connection(xcb_connect(nullptr, nullptr))
    {
        CHECK(connection && !xcb_connection_has_error(connection));
        root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
    }
    ~X() { xcb_disconnect(connection); }

    xcb_atom_t atom(std::string_view name)
    {
        auto [at, inserted] = atoms.try_emplace(std::string(name));
        if (inserted) {
            const auto cookie = xcb_intern_atom(connection, 0, name.size(), name.data());
            Reply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(connection, cookie, nullptr), free);
            CHECK(reply && reply->atom);
            at->second = reply->atom;
        }
        return at->second;
    }

    xcb_window_t make(int x, int y, int width, int height, bool popup = false)
    {
        const xcb_window_t window = xcb_generate_id(connection);
        const std::array<uint32_t, 3> values{0x0030a060, popup, XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_PROPERTY_CHANGE};
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, window, root, x, y, width, height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                          XCB_COPY_FROM_PARENT, XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, values.data());
        return window;
    }

    void map(xcb_window_t window)
    {
        xcb_map_window(connection, window);
        xcb_flush(connection);
    }

    void message(xcb_window_t window, xcb_atom_t type, uint32_t first = 0, uint32_t second = 0, uint32_t third = 0)
    {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.type = type;
        event.window = window;
        event.format = 32;
        event.data.data32[0] = first;
        event.data.data32[1] = second;
        event.data.data32[2] = third;
        xcb_send_event(connection, false, root, XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT,
                       reinterpret_cast<const char *>(&event));
        xcb_flush(connection);
    }

    Reply<xcb_get_property_reply_t> property(xcb_window_t window, xcb_atom_t name, bool remove = false)
    {
        const auto request = xcb_get_property(connection, remove, window, name, XCB_ATOM_ANY, 0, 1048576);
        return {xcb_get_property_reply(connection, request, nullptr), free};
    }

    Reply<xcb_get_geometry_reply_t> geometry(xcb_window_t window)
    {
        return {xcb_get_geometry_reply(connection, xcb_get_geometry(connection, window), nullptr), free};
    }

    xcb_window_t owner(xcb_atom_t selection)
    {
        auto query = xcb_get_selection_owner(connection, selection);
        Reply<xcb_get_selection_owner_reply_t> reply(xcb_get_selection_owner_reply(connection, query, nullptr), free);
        return reply ? reply->owner : 0;
    }

    template<typename T>
    T wait(uint8_t kind, const std::function<bool(const T &)> &matches)
    {
        T value{};
        world.until([&] {
            while (auto *raw = xcb_poll_for_event(connection)) {
                Reply<xcb_generic_event_t> event(raw, free);
                if ((raw->response_type & 0x7f) == kind) {
                    const auto &now = *reinterpret_cast<const T *>(raw);
                    if (matches(now)) {
                        value = now;
                        return true;
                    }
                }
            }
            return false;
        });
        return value;
    }

    World &world;
    xcb_connection_t *connection;
    xcb_window_t root;
    std::map<std::string, xcb_atom_t, std::less<>> atoms;
};

xcb_window_t window(X &x, std::string_view title)
{
    const auto id = x.make(0, 0, 96, 72);
    const auto name = x.atom("_NET_WM_NAME");
    const auto utf8 = x.atom("UTF8_STRING");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, name, utf8, 8, title.size(), title.data());
    constexpr char className[] = "instance\0ExampleEditor";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, sizeof(className), className);
    const auto remove = x.atom("WM_DELETE_WINDOW");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("WM_PROTOCOLS"), XCB_ATOM_ATOM, 32, 1, &remove);
    const auto motif = x.atom("_MOTIF_WM_HINTS");
    const uint32_t hints[] = {2, 0, 0, 0, 0};
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, motif, motif, 32, 5, hints);
    const uint32_t icon[] = {1, 1, 0x80ff5020};
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 32, 3, icon);
    x.map(id);
    return id;
}

void windows(World &world, X &x)
{
    CHECK(x.owner(x.atom("WM_S0")));
    const auto root = x.geometry(x.root);
    CHECK(root && root->width == 300 && root->height == 210);
    const auto main = window(x, "Raw editor");
    world.until([&] { return world.watch.title("Raw editor") != 0; });
    const auto id = world.watch.title("Raw editor");
    auto &desktop = world.engine.desktop();
    CHECK(world.watch.windows.at(id).app == "exampleeditor");
    CHECK(!(world.watch.windows.at(id).states & 64));
    CHECK(world.watch.windows.at(id).picture);
    uint32_t pixel = 0;
    CHECK(pread(world.watch.windows.at(id).picture->memory.get(), &pixel, sizeof(pixel), 0) == sizeof(pixel));
    CHECK(pixel == 0x80802810);
    const auto place = desktop.place(id);
    CHECK(place && place->width == 64 && place->height == 48);
    x.wait<xcb_configure_notify_event_t>(XCB_CONFIGURE_NOTIFY, [&](const auto &event) {
        return event.window == main && (event.response_type & 0x80)
            && event.x == std::lround(place->x * 1.5f) && event.y == std::lround(place->y * 1.5f);
    });

    const auto menu = x.make(45, 30, 24, 24, true);
    x.map(menu);
    world.until([&] { return world.watch.stack.size() == 2; });
    const auto menuId = world.watch.stack.back();
    CHECK(menuId != id);
    const auto menuPlace = desktop.place(menuId);
    CHECK(menuPlace && menuPlace->x == 30 && menuPlace->y == 20 && menuPlace->width == 16);
    CHECK(desktop.focused() == id);
    const uint32_t menuPosition[] = {60, 45};
    xcb_configure_window(x.connection, menu, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y, menuPosition);
    xcb_flush(x.connection);
    world.until([&] {
        const auto moved = desktop.place(menuId);
        return moved && moved->x == 40 && moved->y == 30;
    });
    xcb_destroy_window(x.connection, menu);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.stack.size() == 1; });

    auto &input = world.screen.input();
    input.keyChanged(world.time, KEY_A, true);
    input.keyChanged(world.time, KEY_A, false);
    x.wait<xcb_key_press_event_t>(XCB_KEY_PRESS, [&](const auto &event) {
        return event.event == main && event.detail == KEY_A + 8;
    });

    const auto state = x.atom("_NET_WM_STATE");
    const auto full = x.atom("_NET_WM_STATE_FULLSCREEN");
    x.message(main, state, 1, full);
    world.until([&] { return world.watch.windows.at(id).states & 4; });
    world.until([&] {
        const auto hints = x.property(main, state);
        if (!hints || hints->format != 32) {
            return false;
        }
        const auto *items = static_cast<const uint32_t *>(xcb_get_property_value(hints.get()));
        return std::find(items, items + hints->value_len, full) != items + hints->value_len;
    });
    desktop.setState(id, 4, false);
    world.until([&] { return !(world.watch.windows.at(id).states & 4); });
    const auto protocols = x.atom("WM_PROTOCOLS");
    const auto close = x.atom("WM_DELETE_WINDOW");
    desktop.askToClose(id);
    x.wait<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
        return event.window == main && event.type == protocols && event.data.data32[0] == close;
    });
}

void restart(World &world, X &x)
{
    const pid_t old = world.child();
    CHECK(old > 0 && kill(old, SIGKILL) == 0);
    world.until([&] {
        free(xcb_poll_for_event(x.connection));
        return xcb_connection_has_error(x.connection) && world.watch.windows.empty() && world.child() == 0;
    });
    X fresh(world);
    CHECK(world.child() > 0 && world.child() != old);
    window(fresh, "After restart");
    world.until([&] { return world.watch.title("After restart"); });
}
}

int main()
{
    std::signal(SIGPIPE, SIG_IGN);
    World world;
    X x(world);
    windows(world, x);
    restart(world, x);
}
