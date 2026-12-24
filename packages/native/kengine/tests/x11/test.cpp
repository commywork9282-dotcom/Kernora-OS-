// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../support/check.h"
#include "bridge.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"
#include "settings.h"
#include "x11/server.h"

#include <source_location>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <linux/input-event-codes.h>
#include <set>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <xcb/randr.h>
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
        CHECK(setenv("XDG_CONFIG_HOME", path.c_str(), 1) == 0);
        CHECK(setenv("XCURSOR_PATH", (path + "/icons").c_str(), 1) == 0);
        CHECK(setenv("XCURSOR_THEME", "plain", 1) == 0);
        CHECK(setenv("XCURSOR_SIZE", "24", 1) == 0);
        pointer("plain", {{24, 0xff0000ff}, {36, 0xffff0000}});
        pointer("other", {{36, 0xff00ff00}});
    }
    void pointer(const std::string &theme, const std::vector<std::pair<uint32_t, uint32_t>> &sizes) const
    {
        std::vector<uint32_t> words{0x72756358, 16, 0x10000, static_cast<uint32_t>(sizes.size())};
        uint32_t at = static_cast<uint32_t>(4 * (4 + 3 * sizes.size()));
        for (const auto &[size, color] : sizes) {
            words.insert(words.end(), {0xfffd0002, size, at});
            at += 36 + size * size * 4;
        }
        for (const auto &[size, color] : sizes) {
            words.insert(words.end(), {36, 0xfffd0002, size, 1, size, size, 4, 4, 0});
            words.insert(words.end(), size_t{size} * size, color);
        }
        const std::filesystem::path folder = std::filesystem::path(path) / "icons" / theme / "cursors";
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "left_ptr", std::ios::binary).write(reinterpret_cast<const char *>(words.data()), static_cast<std::streamsize>(words.size() * 4));
    }
    ~Directory()
    {
        std::filesystem::remove_all(path);
    }
    std::string path;
};

struct Watch : kengine::DeskWatcher {
    void windowChanged(kengine::WindowId id, const kengine::WindowInfo *, const kengine::WindowInfo &info) override
    {
        windows.insert_or_assign(id, info);
    }
    void windowClosed(kengine::WindowId id) override { windows.erase(id); }
    void stackChanged(const std::vector<kengine::WindowId> &now) override { stack = now; }
    void desktopShown(bool) override {}
    void desktopAction(uint32_t action, kengine::WindowId window, std::string_view id, uint32_t position, std::string_view name) override
    {
        desktopRequest = {action, window, std::string(id), position, std::string(name)};
    }

    struct Request {
        uint32_t action = 0;
        kengine::WindowId window = 0;
        std::string id;
        uint32_t position = 0;
        std::string name;
    } desktopRequest;
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
    void menuWanted(kengine::WindowId id, kengine::Point at) override
    {
        menu = {id, at.x, at.y};
        ++menus;
    }
    struct Menu {
        kengine::WindowId id = 0;
        float x = 0;
        float y = 0;
    } menu;
    size_t menus = 0;

    kengine::WindowId title(std::string_view title) const
    {
        for (const auto &[id, info] : windows) {
            if (info.title == title && !(info.states & kengine::Unseen)) {
                return id;
            }
        }
        return 0;
    }

    std::map<kengine::WindowId, kengine::WindowInfo> windows;
    std::vector<kengine::WindowId> stack;
};

struct World {
    World()
        : engine(loop, screen, checked({directory.path, {"evdev", "pc105", "us", "", ""}, 1.5f, {0, 0, 0, 1}, [this] { return time; }}))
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
            bridge.forbearance = {300ms, directory.path + "/prompt"};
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
        CHECK(engine.oldPixels() == 0);
    }
    static kengine::Engine::Options checked(kengine::Engine::Options options)
    {
        options.drawing = kengine::Engine::Drawing::Checked;
        return options;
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
    kengine::Nanoseconds time = 5'000'000'000;
    kengine::Loop loop;
    kengine::Headless screen{{300, 210, 60000}, kengine::Headless::Clock::Stepped};
    kengine::Engine engine;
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

    void withdraw(xcb_window_t window)
    {
        xcb_unmap_window(connection, window);
        xcb_unmap_notify_event_t notice{};
        notice.response_type = XCB_UNMAP_NOTIFY;
        notice.event = root;
        notice.window = window;
        xcb_send_event(connection, 0, root, XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, reinterpret_cast<const char *>(&notice));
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
    bool take(uint8_t kind, const std::function<bool(const T &)> &matches)
    {
        while (auto *raw = xcb_poll_for_event(connection)) {
            Reply<xcb_generic_event_t> event(raw, free);
            if ((raw->response_type & 0x7f) == kind && matches(*reinterpret_cast<const T *>(raw))) {
                return true;
            }
        }
        return false;
    }

    template<typename T>
    T wait(uint8_t kind, const std::function<bool(const T &)> &matches,
           const std::source_location &location = std::source_location::current())
    {
        T value{};
        world.until([&] {
            return take<T>(kind, [&](const T &now) {
                if (!matches(now)) {
                    return false;
                }
                value = now;
                return true;
            });
        }, location);
        return value;
    }

    World &world;
    xcb_connection_t *connection;
    xcb_window_t root;
    std::map<std::string, xcb_atom_t, std::less<>> atoms;
};

xcb_window_t window(X &x, std::string_view title, xcb_window_t parent = XCB_WINDOW_NONE, std::optional<uint32_t> desktop = std::nullopt)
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
    std::vector<uint32_t> icon{1, 1, 0xffffffff, 72, 72};
    icon.resize(icon.size() + 72 * 72, 0x80ff5020);
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 32, icon.size(), icon.data());
    if (parent) {
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1, &parent);
    }
    if (desktop) {
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_DESKTOP"), XCB_ATOM_CARDINAL, 32, 1, &*desktop);
    }
    x.map(id);
    return id;
}

void hangs(World &world, X &x)
{
    const std::string prompt = world.directory.path + "/prompt";
    CHECK(bool(std::ofstream(prompt) << "#!/bin/sh\ntrap 'echo > \"$0.end\"; exit 0' TERM\n"
                                        "{ printf '%s\\n' \"$@\"; echo \"$DISPLAY $XDG_ACTIVATION_TOKEN\"; } > \"$0.new\"\n"
                                        "mv \"$0.new\" \"$0.asked\"\nwhile :; do sleep 0.02; done\n"));
    std::filesystem::permissions(prompt, std::filesystem::perms::owner_all);
    const auto asked = [&] { return std::filesystem::exists(prompt + ".asked"); };
    const auto protocols = x.atom("WM_PROTOCOLS");
    const auto pinging = x.atom("_NET_WM_PING");
    const auto remove = x.atom("WM_DELETE_WINDOW");
    const auto number = static_cast<uint32_t>(getpid());
    auto &desktop = world.engine.desktop();
    const auto id = window(x, " Slow\n  X\x01 program ");
    const xcb_atom_t both[] = {remove, pinging};
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, protocols, XCB_ATOM_ATOM, 32, 2, both);
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_PID"), XCB_ATOM_CARDINAL, 32, 1, &number);
    xcb_flush(x.connection);
    world.until([&] {
        const auto known = world.watch.title("Slow X program");
        return known && world.watch.windows.at(known).process == number;
    });
    const auto known = world.watch.title("Slow X program");
    CHECK(x.geometry(id));
    const auto silent = [&] { return bool(world.watch.windows.at(known).states & kengine::NotResponding); };
    const auto ping = [&] {
        bool closing = false;
        const auto event = x.wait<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &message) {
            closing |= message.window == id && message.type == protocols && message.data.data32[0] == remove;
            return message.window == id && message.type == protocols && message.data.data32[0] == pinging;
        });
        CHECK(closing && event.data.data32[2] == id);
        return event.data.data32[1];
    };
    desktop.askToClose(known);
    uint32_t time = ping();
    x.message(x.root, protocols, pinging, time + 1, id);
    world.until(silent);
    CHECK(!asked());
    world.until(asked);
    std::vector<std::string> words;
    {
        std::ifstream file(prompt + ".asked");
        for (std::string line; std::getline(file, line);) {
            words.push_back(line);
        }
    }
    const std::vector<std::string> wanted{"-platform", "xcb", "--pid", std::to_string(number), "--windowname", "Slow X program", "--applicationname", "ExampleEditor",
                                          "--wid", std::to_string(id), "--hostname", "localhost", "--timestamp", std::to_string(time), world.display + " "};
    CHECK(words == wanted);
    CHECK(std::filesystem::remove(prompt + ".asked"));
    x.message(x.root, protocols, pinging, time, id);
    world.until([&] { return !silent() && std::filesystem::exists(prompt + ".end"); });

    desktop.askToClose(known);
    time = ping();
    x.message(x.root, protocols, pinging, time, id);
    const auto end = std::chrono::steady_clock::now() + 400ms;
    while (std::chrono::steady_clock::now() < end) {
        world.turn();
        CHECK(!silent());
        std::this_thread::sleep_for(2ms);
    }
    CHECK(!asked());
    xcb_destroy_window(x.connection, id);
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.windows.contains(known); });
}

void processes(World &world, X &x)
{
    const pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        for (;;) {
            pause();
        }
    }
    X other(world);
    const auto number = static_cast<uint32_t>(child);
    std::array<char, 256> here{};
    gethostname(here.data(), here.size() - 1);
    const auto name = [&](X &owner, xcb_window_t id, std::string_view machine) {
        xcb_change_property(owner.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, 8, machine.size(), machine.data());
        xcb_change_property(owner.connection, XCB_PROP_MODE_REPLACE, id, owner.atom("_NET_WM_PID"), XCB_ATOM_CARDINAL, 32, 1, &number);
        xcb_flush(owner.connection);
    };
    const auto processOf = [&](std::string_view title) {
        const auto at = world.watch.windows.find(world.watch.title(title));
        return at == world.watch.windows.end() ? ~0u : at->second.process;
    };
    const auto far = window(x, "Far away");
    world.until([&] { return processOf("Far away") == 0; });
    name(x, far, "elsewhere.example");
    const auto near = window(other, "Close by");
    name(other, near, here.data());
    world.until([&] { return processOf("Close by") == number; });
    CHECK(processOf("Far away") == 0);
    const auto coloursOf = [&](std::string_view title) {
        const auto at = world.watch.windows.find(world.watch.title(title));
        return at == world.watch.windows.end() ? std::string("-") : at->second.colours;
    };
    const auto scheme = x.atom("_KDE_NET_WM_COLOR_SCHEME");
    CHECK(coloursOf("Far away").empty());
    constexpr std::string_view dark = "BreezeDark";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, far, scheme, x.atom("UTF8_STRING"), 8, dark.size(), dark.data());
    xcb_flush(x.connection);
    world.until([&] { return coloursOf("Far away") == dark; });
    constexpr std::string_view light = "BreezeLight";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, far, scheme, x.atom("UTF8_STRING"), 8, light.size(), light.data());
    xcb_flush(x.connection);
    world.until([&] { return coloursOf("Far away") == light; });
    xcb_delete_property(x.connection, far, scheme);
    xcb_flush(x.connection);
    world.until([&] { return coloursOf("Far away").empty(); });
    const auto opacityOf = [&](std::string_view title) {
        const auto at = world.watch.windows.find(world.watch.title(title));
        return at == world.watch.windows.end() ? -1 : at->second.opacity;
    };
    CHECK(opacityOf("Far away") == 1);
    const uint32_t half = 0x80000000;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, far, x.atom("_NET_WM_WINDOW_OPACITY"), XCB_ATOM_CARDINAL, 32, 1, &half);
    xcb_flush(x.connection);
    world.until([&] { return std::abs(opacityOf("Far away") - 0.5f) < 0.001f; });
    xcb_delete_property(x.connection, far, x.atom("_NET_WM_WINDOW_OPACITY"));
    xcb_flush(x.connection);
    world.until([&] { return opacityOf("Far away") == 1; });
    xcb_destroy_window(x.connection, far);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.title("Far away") == 0; });
    CHECK(waitpid(child, nullptr, WNOHANG) == 0);

    world.engine.desktop().kill(world.watch.title("Close by"));
    int status = 0;
    world.until([&] { return waitpid(child, &status, WNOHANG) == child; });
    CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM);
    world.until([&] {
        free(xcb_poll_for_event(other.connection));
        return xcb_connection_has_error(other.connection) && world.watch.title("Close by") == 0;
    });
    CHECK(!xcb_connection_has_error(x.connection));
}

void desktops(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    CHECK(desktop.configureDesktops({{"first", "Work"}, {"second", "Play"}}, 1, "first"));
    const auto count = x.atom("_NET_NUMBER_OF_DESKTOPS");
    const auto current = x.atom("_NET_CURRENT_DESKTOP");
    const auto membership = x.atom("_NET_WM_DESKTOP");
    const auto cardinal = [&](xcb_window_t xid, xcb_atom_t field) {
        const auto reply = x.property(xid, field);
        uint32_t value = UINT32_MAX - 1;
        if (reply && reply->type == XCB_ATOM_CARDINAL && reply->format == 32 && xcb_get_property_value_length(reply.get()) == static_cast<int>(sizeof(value))) {
            std::memcpy(&value, xcb_get_property_value(reply.get()), sizeof(value));
        }
        return value;
    };
    world.until([&] { return cardinal(x.root, count) == 2 && cardinal(x.root, current) == 0; });
    const auto rooms = x.property(x.root, x.atom("_NET_WORKAREA"));
    CHECK(rooms && rooms->type == XCB_ATOM_CARDINAL && rooms->value_len == 8);
    constexpr std::array<uint32_t, 8> wholeTwice{0, 0, 300, 210, 0, 0, 300, 210};
    CHECK(std::memcmp(xcb_get_property_value(rooms.get()), wholeTwice.data(), sizeof(wholeTwice)) == 0);
    const auto viewport = x.property(x.root, x.atom("_NET_DESKTOP_VIEWPORT"));
    CHECK(viewport && viewport->value_len == 4);
    const auto layout = [&] {
        const auto reply = x.property(x.root, x.atom("_NET_DESKTOP_LAYOUT"));
        std::array<uint32_t, 4> values{};
        if (reply && reply->type == XCB_ATOM_CARDINAL && reply->format == 32 && reply->value_len == values.size()) {
            std::memcpy(values.data(), xcb_get_property_value(reply.get()), sizeof(values));
        }
        return values;
    };
    CHECK((layout() == std::array<uint32_t, 4>{0, 2, 1, 0}));
    CHECK(desktop.configureDesktops({{"first", "Work"}, {"second", "Play"}, {"third", "Rest"}}, 2, "first"));
    world.until([&] { return layout() == std::array<uint32_t, 4>{0, 2, 2, 0}; });
    CHECK(desktop.configureDesktops({{"first", "Work"}, {"second", "Play"}}, 1, "first"));
    world.until([&] { return layout() == std::array<uint32_t, 4>{0, 2, 1, 0} && cardinal(x.root, count) == 2; });
    const auto names = x.property(x.root, x.atom("_NET_DESKTOP_NAMES"));
    CHECK(names && names->type == x.atom("UTF8_STRING") && names->format == 8);
    CHECK(xcb_get_property_value_length(names.get()) == 10);
    CHECK(std::memcmp(xcb_get_property_value(names.get()), "Work\0Play\0", 10) == 0);
    x.message(x.root, count, 3);
    world.until([&] { return world.watch.desktopRequest.action == 8 && world.watch.desktopRequest.position == 3; });
    constexpr char renamed[] = "Office\0Play";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, x.root, x.atom("_NET_DESKTOP_NAMES"), x.atom("UTF8_STRING"), 8, sizeof(renamed), renamed);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.desktopRequest.action == 9; });
    CHECK(world.watch.desktopRequest.id == "first" && world.watch.desktopRequest.name == "Office");
    const auto xid = window(x, "Desktop member");
    world.until([&] { return world.watch.title("Desktop member") && cardinal(xid, membership) == 0; });
    const auto id = world.watch.title("Desktop member");
    x.message(x.root, current, 1);
    world.until([&] { return world.watch.desktopRequest.action == 1 && world.watch.desktopRequest.id == "second"; });
    desktop.switchDesktop("second");
    world.until([&] { return cardinal(x.root, current) == 1; });

    x.message(xid, membership, 1);
    world.until([&] { return world.watch.desktopRequest.action == 7 && world.watch.desktopRequest.window == id; });
    CHECK(world.watch.desktopRequest.id == "second");
    desktop.setWindowDesktops(id, {"second"});
    world.until([&] { return cardinal(xid, membership) == 1; });
    desktop.setWindowDesktops(id, {});
    world.until([&] { return cardinal(xid, membership) == UINT32_MAX; });
    world.watch.desktopRequest = {};
    window(x, "Assigned at map", XCB_WINDOW_NONE, 0);
    world.until([&] {
        const auto mapped = world.watch.title("Assigned at map");
        return mapped && world.watch.desktopRequest.window == mapped;
    });
    CHECK(world.watch.desktopRequest.action == 7 && world.watch.desktopRequest.id == "first");
}

void windows(World &world, X &x)
{
    const auto wmSelection = x.atom("WM_S0");
    world.until([&] { return x.owner(wmSelection) != 0; });
    CHECK(x.owner(x.atom("_NET_WM_CM_S0")) == x.owner(wmSelection));
    const auto root = x.geometry(x.root);
    CHECK(root && root->width == 300 && root->height == 210);
    const auto main = window(x, "Raw editor");
    world.until([&] { return world.watch.title("Raw editor") != 0; });
    const auto id = world.watch.title("Raw editor");
    auto &desktop = world.engine.desktop();
    CHECK(world.watch.windows.at(id).app == "ExampleEditor");
    CHECK(world.watch.windows.at(id).hints >> 24 == (kengine::Exact | kengine::Classed));
    CHECK(!(world.watch.windows.at(id).states & 64));
    const auto pictures = [&] {
        std::vector<uint32_t> sides;
        if (const auto &all = world.watch.windows.at(id).icon.pictures) {
            for (const auto &size : all->sizes) {
                sides.push_back(size.width);
            }
        }
        return sides;
    };
    CHECK(pictures() == std::vector<uint32_t>{72});
    uint32_t pixel = 0;
    CHECK(pread(world.watch.windows.at(id).icon.pictures->memory.get(), &pixel, sizeof(pixel), 0) == sizeof(pixel));
    CHECK(pixel == 0x80802810);
    const auto place = desktop.place(id);
    CHECK(place && place->width == 64 && place->height == 48);
    x.wait<xcb_configure_notify_event_t>(XCB_CONFIGURE_NOTIFY, [&](const auto &event) {
        return event.window == main && (event.response_type & 0x80)
            && event.x == std::lround(place->x * 1.5f) && event.y == std::lround(place->y * 1.5f);
    });
    const auto child = window(x, "Transient", main);
    world.until([&] { return world.watch.title("Transient") != 0; });
    const auto childId = world.watch.title("Transient");
    CHECK(world.watch.windows.at(childId).parent == id);
    CHECK(world.watch.stack.back() == childId);
    xcb_destroy_window(x.connection, child);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.stack.size() == 1 && desktop.focused() == id; });

    const auto peer = window(x, "Another editor");
    world.until([&] { return world.watch.title("Another editor") != 0; });
    const auto peerId = world.watch.title("Another editor");
    world.screen.input().keyChanged(world.time, KEY_A, true);
    world.screen.input().keyChanged(world.time, KEY_A, false);
    const uint32_t used = kengine::activationTimestamp();
    x.message(main, x.atom("_NET_ACTIVE_WINDOW"), 1, used - 100);
    world.until([&] { return world.watch.windows.at(id).states & kengine::DemandsAttention; });
    CHECK(desktop.focused() == peerId);
    world.until([&] { return kengine::activationTimestamp() != used; });
    const uint32_t timestamp = kengine::activationTimestamp();
    x.message(main, x.atom("_NET_ACTIVE_WINDOW"), 1, timestamp);
    world.until([&] { return desktop.focused() == id && world.watch.stack.back() == id && !(world.watch.windows.at(id).states & kengine::DemandsAttention); });
    world.until([&] {
        const auto stacking = x.property(x.root, x.atom("_NET_CLIENT_LIST_STACKING"));
        if (!stacking || stacking->format != 32 || stacking->value_len != 2) {
            return false;
        }
        const auto *order = static_cast<const xcb_window_t *>(xcb_get_property_value(stacking.get()));
        return order[0] == peer && order[1] == main;
    });
    xcb_destroy_window(x.connection, peer);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.stack.size() == 1; });

    std::vector<uint32_t> icons;
    for (const uint32_t side : {256u, 8u, 32u, 24u, 200u, 1200u, 80u, 100u, 48u}) {
        icons.insert(icons.end(), {side, side});
        icons.resize(icons.size() + size_t{side} * side, 0xff000000 | side);
    }
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, main, x.atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 32, icons.size(), icons.data());
    xcb_flush(x.connection);
    world.until([&] { return pictures() == std::vector<uint32_t>{256, 24, 200, 80, 100, 48}; });
    const uint32_t badIcon[] = {UINT32_MAX, UINT32_MAX, 0};
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, main, x.atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 32, 3, badIcon);
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.windows.at(id).icon.pictures; });

    const auto menu = x.make(45, 30, 24, 24, true);
    const auto windowType = x.atom("_NET_WM_WINDOW_TYPE");
    const auto menuType = x.atom("_NET_WM_WINDOW_TYPE_POPUP_MENU");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, menu, windowType, XCB_ATOM_ATOM, 32, 1, &menuType);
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
    auto &input = world.screen.input();
    input.pointerPlaced(world.time, (place->x + 5) / 200, (place->y + 5) / 140);
    input.pointerButton(world.time, BTN_LEFT, true);
    input.pointerButton(world.time, BTN_LEFT, false);
    x.wait<xcb_unmap_notify_event_t>(XCB_UNMAP_NOTIFY, [&](const auto &event) { return event.window == menu; });
    world.until([&] { return world.watch.stack.size() == 1; });
    CHECK(desktop.focused() == id);

    const auto tooltip = x.make(std::lround((place->x + 5) * 1.5f), std::lround((place->y + 5) * 1.5f), 24, 24, true);
    const auto tooltipType = x.atom("_NET_WM_WINDOW_TYPE_TOOLTIP");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, tooltip, windowType, XCB_ATOM_ATOM, 32, 1, &tooltipType);
    x.map(tooltip);
    world.until([&] { return world.watch.stack.size() == 2; });
    CHECK(desktop.focused() == id);
    input.pointerPlaced(world.time, (place->x + 10) / 200, (place->y + 10) / 140);
    input.pointerButton(world.time, BTN_LEFT, true);
    input.pointerButton(world.time, BTN_LEFT, false);
    x.wait<xcb_unmap_notify_event_t>(XCB_UNMAP_NOTIFY, [&](const auto &event) { return event.window == tooltip; });
    world.until([&] { return world.watch.stack.size() == 1; });

    const uint32_t buttonEvents = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_PROPERTY_CHANGE
        | XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE;
    xcb_change_window_attributes(x.connection, main, XCB_CW_EVENT_MASK, &buttonEvents);
    CHECK(x.geometry(main));
    constexpr std::array<uint8_t, BTN_JOYSTICK - BTN_MOUSE> xButtons{1, 3, 2, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
    for (uint32_t button = BTN_MOUSE; button < BTN_JOYSTICK; ++button) {
        const auto detail = xButtons[button - BTN_MOUSE];
        input.pointerButton(world.time, button, true);
        input.pointerButton(world.time, button, false);
        x.wait<xcb_button_press_event_t>(XCB_BUTTON_PRESS, [&](const auto &event) {
            return event.event == main && event.detail == detail;
        });
        x.wait<xcb_button_release_event_t>(XCB_BUTTON_RELEASE, [&](const auto &event) {
            return event.event == main && event.detail == detail;
        });
    }
    input.pointerAxis(world.time, true, 15, 120, kengine::AxisSource::Wheel);
    x.wait<xcb_button_press_event_t>(XCB_BUTTON_PRESS, [&](const auto &event) {
        return event.event == main && event.detail == 7;
    });
    x.wait<xcb_button_release_event_t>(XCB_BUTTON_RELEASE, [&](const auto &event) {
        return event.event == main && event.detail == 7;
    });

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
    const auto above = x.atom("_NET_WM_STATE_ABOVE");
    const auto below = x.atom("_NET_WM_STATE_BELOW");
    const auto listed = [&](xcb_atom_t atom) {
        const auto hints = x.property(main, state);
        if (!hints || hints->format != 32) {
            return false;
        }
        const auto *items = static_cast<const uint32_t *>(xcb_get_property_value(hints.get()));
        return std::find(items, items + hints->value_len, atom) != items + hints->value_len;
    };
    x.message(main, state, 1, above);
    world.until([&] { return (world.watch.windows.at(id).states & 16384) && listed(above); });
    x.message(main, state, 1, below);
    world.until([&] { return (world.watch.windows.at(id).states & 32768) && !(world.watch.windows.at(id).states & 16384) && !listed(above) && listed(below); });
    x.message(main, state, 0, below);
    world.until([&] { return !(world.watch.windows.at(id).states & (16384 | 32768)) && !listed(above) && !listed(below); });
    const auto protocols = x.atom("WM_PROTOCOLS");
    const auto close = x.atom("WM_DELETE_WINDOW");
    desktop.askToClose(id);
    x.wait<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
        return event.window == main && event.type == protocols && event.data.data32[0] == close;
    });
    const auto menuMessage = x.atom("_GTK_SHOW_WINDOW_MENU");
    const auto supported = x.property(x.root, x.atom("_NET_SUPPORTED"));
    CHECK(supported && supported->format == 32);
    const auto *supportedAtoms = static_cast<const xcb_atom_t *>(xcb_get_property_value(supported.get()));
    CHECK(std::find(supportedAtoms, supportedAtoms + supported->value_len, menuMessage) != supportedAtoms + supported->value_len);
    const auto corner = desktop.place(id);
    CHECK(corner.has_value());
    world.until([&] {
        const auto now = x.geometry(main);
        return now && now->x == std::lround(corner->x * 1.5f) && now->y == std::lround(corner->y * 1.5f);
    });
    x.message(main, menuMessage, 0, static_cast<uint32_t>(std::lround(corner->x * 1.5f)) + 30, static_cast<uint32_t>(std::lround(corner->y * 1.5f)) + 15);
    world.until([&] { return world.watch.menus == 1; });
    CHECK(world.watch.menu.id == id);
    CHECK(std::abs(world.watch.menu.x - corner->x - 20) < 0.01f && std::abs(world.watch.menu.y - corner->y - 10) < 0.01f);
}

struct Framer final : kengine::WindowOwner {
    void configure(uint32_t, uint32_t, kengine::Size, uint32_t, float) override {}
    void close(uint32_t) override {}
    void placed(uint32_t, kengine::Point) override {}
    void bounds(uint32_t, kengine::Size) override {}
    uint32_t process() const override { return 0; }
    void pointerEnter(uint32_t, kengine::LayerId, kengine::Point) override {}
    void pointerLeave(uint32_t, kengine::LayerId) override {}
    void pointerMotion(kengine::Nanoseconds, kengine::Point) override {}
    void pointerButton(uint32_t, kengine::Nanoseconds, uint32_t, bool) override {}
    void pointerAxis(kengine::Nanoseconds, bool, float, int32_t, uint32_t) override {}
    void keyboardEnter(uint32_t, uint32_t, const std::vector<uint32_t> &) override {}
    void keyboardLeave(uint32_t, uint32_t) override {}
    void key(uint32_t, kengine::Nanoseconds, uint32_t, bool) override {}
    void modifiers(uint32_t, const kengine::Modifiers &) override {}
    void touchDown(uint32_t, kengine::Nanoseconds, kengine::LayerId, int32_t, kengine::Point) override {}
    void touchMotion(kengine::Nanoseconds, int32_t, kengine::Point) override {}
    void touchUp(uint32_t, kengine::Nanoseconds, int32_t) override {}
    void touchCancel() override {}
};

struct Pixels {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool operator==(const Pixels &) const = default;
};

struct Wish {
    Pixels at;
    uint32_t flags = 0;
    uint32_t gravity = 0;
    bool framed = false;
    int border = 0;
    std::array<uint32_t, 4> margins{};
    Pixels limits{};
    const char *state = nullptr;
};

void setLimits(X &x, xcb_window_t id, const Wish &wish)
{
    std::array<uint32_t, 18> hints{};
    hints[0] = wish.flags | (wish.gravity ? 512u : 0u) | (wish.limits.width ? 16u : 0u) | (wish.limits.x ? 32u : 0u);
    hints[5] = static_cast<uint32_t>(wish.limits.width);
    hints[6] = static_cast<uint32_t>(wish.limits.height);
    hints[7] = static_cast<uint32_t>(wish.limits.x);
    hints[8] = static_cast<uint32_t>(wish.limits.y);
    hints[17] = wish.gravity;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, hints.size(), hints.data());
}

xcb_window_t wishing(X &x, std::string_view title, const Wish &wish)
{
    const auto id = x.make(wish.at.x, wish.at.y, wish.at.width, wish.at.height);
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_NAME"), x.atom("UTF8_STRING"), 8, title.size(), title.data());
    if (!wish.framed) {
        const auto motif = x.atom("_MOTIF_WM_HINTS");
        const uint32_t hints[] = {2, 0, 0, 0, 0};
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, motif, motif, 32, 5, hints);
    }
    if (wish.border) {
        const auto border = static_cast<uint32_t>(wish.border);
        xcb_configure_window(x.connection, id, XCB_CONFIG_WINDOW_BORDER_WIDTH, &border);
    }
    if (std::ranges::any_of(wish.margins, [](uint32_t margin) { return margin != 0; })) {
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_GTK_FRAME_EXTENTS"), XCB_ATOM_CARDINAL, 32, 4, wish.margins.data());
    }
    if (wish.state) {
        const auto state = x.atom(wish.state);
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_STATE"), XCB_ATOM_ATOM, 32, 1, &state);
    }
    setLimits(x, id, wish);
    x.map(id);
    return id;
}

void places(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    const auto now = [&](xcb_window_t id) {
        const auto geometry = x.geometry(id);
        return geometry ? Pixels{geometry->x, geometry->y, geometry->width, geometry->height} : Pixels{};
    };
    const auto stands = [&](xcb_window_t id, const Pixels &wanted, const std::source_location &location = std::source_location::current()) {
        const auto deadline = std::chrono::steady_clock::now() + 4s;
        while (now(id) != wanted && std::chrono::steady_clock::now() < deadline) {
            world.turn();
            std::this_thread::sleep_for(1ms);
        }
        const Pixels last = now(id);
        if (last != wanted) {
            std::fprintf(stderr, "%s:%u: window at %d,%d %dx%d\n", location.file_name(), location.line(), last.x, last.y, last.width, last.height);
        }
        CHECK(last == wanted);
    };
    const auto shown = [&](std::string_view title, const std::source_location &location = std::source_location::current()) {
        world.until([&] { return world.watch.title(title) != 0; }, location);
        return world.watch.title(title);
    };
    const auto frame = [&](kengine::WindowId id) {
        const kengine::Rect &place = world.watch.windows.at(id).place;
        const auto pixels = [](float length) { return static_cast<int>(std::lround(length * 1.5f)); };
        return Pixels{pixels(place.x), pixels(place.y), pixels(place.width), pixels(place.height)};
    };
    const auto gone = [&](xcb_window_t id, std::string_view title, const std::source_location &location = std::source_location::current()) {
        xcb_destroy_window(x.connection, id);
        xcb_flush(x.connection);
        world.until([&] { return world.watch.title(title) == 0; }, location);
    };
    const auto request = [&](xcb_window_t id, uint16_t parts, const std::vector<uint32_t> &values) {
        xcb_configure_window(x.connection, id, parts, values.data());
        xcb_flush(x.connection);
    };
    constexpr uint16_t position = XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y;
    constexpr uint16_t size = XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT;
    const auto numbers = [&](xcb_window_t id, std::string_view name) {
        const auto reply = x.property(id, x.atom(name));
        std::vector<uint32_t> values;
        if (reply && reply->type == XCB_ATOM_CARDINAL && reply->format == 32) {
            const auto *data = static_cast<const uint32_t *>(xcb_get_property_value(reply.get()));
            values.assign(data, data + reply->value_len);
        }
        return values;
    };

    const auto check = x.property(x.root, x.atom("_NET_SUPPORTING_WM_CHECK"));
    CHECK(check && check->value_len == 1);
    const auto name = x.property(*static_cast<const xcb_window_t *>(xcb_get_property_value(check.get())), x.atom("_NET_WM_NAME"));
    CHECK(name && std::string_view(static_cast<const char *>(xcb_get_property_value(name.get())), name->value_len) == "KWin");
    CHECK((numbers(x.root, "_NET_DESKTOP_GEOMETRY") == std::vector<uint32_t>{200, 140}));

    {
        const auto id = wishing(x, "Asks", {.at = {30, 45, 96, 72}, .flags = 1, .border = 4});
        const auto window = shown("Asks");
        stands(id, {30, 45, 96, 72});
        CHECK(x.geometry(id)->border_width == 0);
        CHECK((frame(window) == Pixels{30, 45, 96, 72}));
        request(id, position, {60, 30});
        stands(id, {60, 30, 96, 72});
        x.wait<xcb_configure_notify_event_t>(XCB_CONFIGURE_NOTIFY, [&](const auto &event) {
            return event.window == id && event.response_type & 0x80 && event.x == 60 && event.y == 30 && event.width == 96;
        });
        request(id, XCB_CONFIG_WINDOW_X, {90});
        stands(id, {90, 30, 96, 72});
        request(id, size, {120, 90});
        stands(id, {90, 30, 120, 90});
        world.until([&] { return frame(window) == Pixels{90, 30, 120, 90}; });
        request(id, position | size, {250, 180, 96, 72});
        stands(id, {204, 138, 96, 72});
        request(id, position, {204, 138});
        x.wait<xcb_configure_notify_event_t>(XCB_CONFIGURE_NOTIFY, [&](const auto &event) {
            return event.window == id && event.response_type & 0x80 && event.x == 204 && event.y == 138;
        });
        request(id, position | XCB_CONFIG_WINDOW_BORDER_WIDTH, {30, 30, 3});
        stands(id, {30, 30, 96, 72});
        CHECK(x.geometry(id)->border_width == 0);

        desktop.setTile(window, kengine::LeftEdge | kengine::TopEdge | kengine::BottomEdge);
        stands(id, {0, 0, 150, 210});
        world.until([&] { return frame(window) == Pixels{0, 0, 150, 210}; });
        request(id, size, {180, 210});
        stands(id, {0, 0, 180, 210});
        world.until([&] { return !(world.watch.windows.at(window).states & kengine::TiledLeft); });
        request(id, position | size, {30, 30, 96, 72});
        stands(id, {30, 30, 96, 72});
        desktop.setState(window, kengine::Maximised, true);
        stands(id, {0, 0, 300, 210});
        request(id, size, {240, 180});
        stands(id, {0, 0, 240, 180});
        CHECK(world.watch.windows.at(window).states & kengine::Maximised);
        desktop.setState(window, kengine::Maximised, false);
        stands(id, {30, 30, 96, 72});
        setLimits(x, id, {.at = {}, .gravity = XCB_GRAVITY_SOUTH_EAST, .limits = {0, 0, 111, 90}});
        xcb_flush(x.connection);
        stands(id, {15, 12, 111, 90});
        request(id, size, {126, 105});
        stands(id, {0, 0, 126, 105});
        x.message(id, x.atom("_NET_MOVERESIZE_WINDOW"), XCB_GRAVITY_NORTH_WEST | 1 << 8 | 1 << 9, 270, 60);
        stands(id, {270, 60, 126, 105});
        gone(id, "Asks");
    }
    {
        const auto id = wishing(x, "Beyond", {.at = {303, 30, 96, 72}, .flags = 4});
        shown("Beyond");
        world.until([&] { return now(id).x != 303; });
        const auto plain = wishing(x, "No wish", {.at = {30, 45, 96, 72}});
        shown("No wish");
        world.until([&] { return now(plain).x != 30; });
        CHECK(now(plain).x > 90 && now(plain).y > 60);
        CHECK(now(id).x > 90 && now(id).y > 60 && now(id).x < 204);
        gone(plain, "No wish");
        gone(id, "Beyond");
        const auto edge = wishing(x, "At the edge", {.at = {285, 195, 96, 72}, .flags = 4});
        shown("At the edge");
        stands(edge, {204, 138, 96, 72});
        gone(edge, "At the edge");
    }
    {
        const auto id = wishing(x, "Shadowed", {.at = {15, 15, 126, 111}, .flags = 1, .margins = {12, 18, 9, 21}});
        const auto window = shown("Shadowed");
        stands(id, {15, 15, 126, 111});
        CHECK((frame(window) == Pixels{27, 24, 96, 81}));
        x.message(id, x.atom("_GTK_SHOW_WINDOW_MENU"), 0, 15 + 12 + 30, 15 + 9 + 15);
        const auto menus = world.watch.menus;
        world.until([&] { return world.watch.menus > menus || world.watch.menu.id == window; });
        CHECK(std::abs(world.watch.menu.x - 38) < 0.01f && std::abs(world.watch.menu.y - 26) < 0.01f);
        desktop.setState(window, kengine::Maximised, true);
        stands(id, {-12, -9, 330, 240});
        constexpr std::array<uint32_t, 4> none{};
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_GTK_FRAME_EXTENTS"), XCB_ATOM_CARDINAL, 32, 4, none.data());
        xcb_flush(x.connection);
        stands(id, {0, 0, 300, 210});
        world.until([&] { return frame(window) == Pixels{0, 0, 300, 210}; });
        desktop.setState(window, kengine::Maximised, false);
        stands(id, {27, 24, 96, 81});
        gone(id, "Shadowed");
    }
    {
        const auto id = wishing(x, "Large", {.at = {30, 30, 300, 210}, .flags = 1});
        const auto window = shown("Large");
        stands(id, {0, 0, 300, 210});
        world.until([&] { return world.watch.windows.at(window).states & kengine::Maximised; });
        desktop.setState(window, kengine::Maximised, false);
        world.until([&] { return now(id).width < 300; });
        stands(id, {0, 0, 200, 140});
        gone(id, "Large");
        const auto fixed = wishing(x, "Large and fixed", {.at = {0, 0, 330, 240}, .flags = 1, .limits = {330, 240, 330, 240}});
        const auto still = shown("Large and fixed");
        stands(fixed, {0, 0, 330, 240});
        CHECK(!(world.watch.windows.at(still).states & kengine::Maximised));
        gone(fixed, "Large and fixed");
        const auto tall = wishing(x, "Tall", {.at = {30, 30, 90, 240}, .flags = 1});
        const auto column = shown("Tall");
        stands(tall, {30, 0, 90, 210});
        CHECK((world.watch.windows.at(column).states & kengine::anyMaximised) == kengine::MaximisedAlong);
        desktop.setState(column, kengine::Maximised, false);
        stands(tall, {30, 0, 90, 140});
        gone(tall, "Tall");
        const auto fresh = wishing(x, "Fresh", {.at = {30, 45, 90, 60}, .flags = 1, .state = "_NET_WM_STATE_MAXIMIZED_HORZ"});
        const auto opened = shown("Fresh");
        stands(fresh, {0, 45, 300, 60});
        desktop.setState(opened, kengine::Maximised, true);
        stands(fresh, {0, 0, 300, 210});
        desktop.setState(opened, kengine::Maximised, false);
        stands(fresh, {30, 45, 90, 60});
        gone(fresh, "Fresh");
    }

    {
        const auto first = wishing(x, "First", {.at = {30, 30, 96, 72}, .flags = 1});
        const auto one = shown("First");
        const auto second = wishing(x, "Second", {.at = {60, 60, 96, 72}, .flags = 1});
        const auto two = shown("Second");
        const auto third = wishing(x, "Third", {.at = {180, 120, 96, 72}, .flags = 1});
        const auto three = shown("Third");
        using Order = std::vector<kengine::WindowId>;
        const auto order = [&] {
            Order ours = world.watch.stack;
            std::erase_if(ours, [&](kengine::WindowId id) { return id != one && id != two && id != three; });
            return ours;
        };
        const auto stacked = [&](const Order &wanted, const std::source_location &location = std::source_location::current()) {
            world.until([&] { return order() == wanted; }, location);
        };
        const auto attention = [&](kengine::WindowId id) { return bool(world.watch.windows.at(id).states & kengine::DemandsAttention); };
        stacked({one, two, three});
        const uint16_t mode = XCB_CONFIG_WINDOW_STACK_MODE;
        const uint16_t beside = XCB_CONFIG_WINDOW_SIBLING | XCB_CONFIG_WINDOW_STACK_MODE;
        request(first, beside, {second, XCB_STACK_MODE_ABOVE});
        stacked({two, one, three});
        request(third, beside, {second, XCB_STACK_MODE_BELOW});
        stacked({three, two, one});
        request(third, beside, {first, XCB_STACK_MODE_TOP_IF});
        request(second, beside, {first, XCB_STACK_MODE_TOP_IF});
        world.until([&] { return attention(two); });
        CHECK(!attention(three) && (order() == Order{three, two, one}));
        CHECK(desktop.focused() == three);
        request(third, mode, {XCB_STACK_MODE_ABOVE});
        stacked({two, one, three});
        CHECK(!attention(three));
        request(third, mode, {XCB_STACK_MODE_BELOW});
        stacked({three, two, one});
        request(second, beside, {first, XCB_STACK_MODE_OPPOSITE});
        stacked({three, one, two});
        request(second, mode, {XCB_STACK_MODE_OPPOSITE});
        stacked({two, three, one});
        x.message(second, x.atom("_NET_RESTACK_WINDOW"), 2, 0, XCB_STACK_MODE_ABOVE);
        stacked({three, one, two});
        for (const auto &[id, title] : {std::pair{first, "First"}, std::pair{second, "Second"}, std::pair{third, "Third"}}) {
            gone(id, title);
        }
    }

    Framer framer;
    CHECK(desktop.offerFrames(framer, {{2, 20, 4, 6}, 4, 8}));
    {
        const auto id = wishing(x, "One way", {.at = {60, 60, 90, 60}, .flags = 1, .framed = true});
        shown("One way");
        stands(id, {63, 90, 90, 60});
        const auto along = x.atom("_NET_WM_STATE_MAXIMIZED_VERT");
        const auto across = x.atom("_NET_WM_STATE_MAXIMIZED_HORZ");
        const auto filled = [&](bool wide, bool high, const std::source_location &location = std::source_location::current()) {
            world.until([&] {
                const auto reply = x.property(id, x.atom("_NET_WM_STATE"));
                const std::span names(static_cast<const xcb_atom_t *>(xcb_get_property_value(reply.get())), reply->value_len);
                return std::ranges::count(names, across) == wide && std::ranges::count(names, along) == high;
            }, location);
        };
        const auto state = x.atom("_NET_WM_STATE");
        x.message(id, state, 1, along);
        stands(id, {63, 30, 90, 171});
        filled(false, true);
        request(id, XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_HEIGHT, {30, 60});
        request(id, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, {30, 30, 120, 60});
        stands(id, {33, 30, 120, 171});
        x.message(id, state, 2, along, across);
        stands(id, {3, 90, 291, 60});
        filled(true, false);
        x.message(id, state, 1, along);
        stands(id, {3, 30, 291, 171});
        filled(true, true);
        x.message(id, state, 0, across);
        stands(id, {33, 30, 120, 171});
        filled(false, true);
        x.message(id, state, 0, along, across);
        stands(id, {33, 90, 120, 60});
        filled(false, false);
        gone(id, "One way");
        const auto wide = wishing(x, "Wide", {.at = {60, 60, 90, 60}, .flags = 1, .framed = true, .state = "_NET_WM_STATE_MAXIMIZED_HORZ"});
        shown("Wide");
        stands(wide, {3, 90, 291, 60});
        x.message(wide, state, 0, across);
        stands(wide, {63, 90, 90, 60});
        gone(wide, "Wide");
    }
    for (uint32_t gravity = 1; gravity <= XCB_GRAVITY_STATIC; ++gravity) {
        const auto id = wishing(x, "Hiding", {.at = {60, 60, 90, 60}, .flags = 1, .gravity = gravity, .framed = true});
        const auto first = shown("Hiding");
        world.until([&] { return numbers(id, "_NET_FRAME_EXTENTS").size() == 4 && numbers(id, "_NET_WM_DESKTOP").size() == 1 && now(id) != Pixels{}; });
        world.until([&] { return std::ranges::find(world.watch.stack, first) != world.watch.stack.end(); });
        const Pixels before = frame(first);
        if (gravity == XCB_GRAVITY_STATIC) {
            desktop.setState(first, kengine::KeptAbove, true);
            world.until([&] {
                const auto states = x.property(id, x.atom("_NET_WM_STATE"));
                const std::span names(static_cast<const xcb_atom_t *>(xcb_get_property_value(states.get())), states->value_len);
                return std::ranges::count(names, x.atom("_NET_WM_STATE_ABOVE")) == 1 && std::ranges::count(names, x.atom("_NET_WM_STATE_STAYS_ON_TOP")) == 1;
            });
        }
        x.withdraw(id);
        world.until([&] { return !world.watch.title("Hiding"); });
        stands(id, {60, 60, 90, 60});
        const auto kept = x.property(id, x.atom("_NET_WM_STATE"));
        CHECK(kept && kept->type == XCB_ATOM_ATOM && !kept->value_len);
        for (const auto each : {"WM_STATE", "_NET_WM_DESKTOP", "_NET_FRAME_EXTENTS", "_KDE_NET_WM_FRAME_STRUT"}) {
            const auto left = x.property(id, x.atom(each));
            CHECK(left && left->type == XCB_ATOM_NONE);
        }
        x.map(id);
        const auto second = shown("Hiding");
        world.until([&] { return std::ranges::find(world.watch.stack, second) != world.watch.stack.end(); });
        CHECK(second != first && frame(second) == before && !(world.watch.windows.at(second).states & kengine::KeptAbove));
        gone(id, "Hiding");
    }
    {
        const auto id = wishing(x, "Framed", {.at = {60, 60, 90, 60}, .flags = 1, .framed = true});
        const auto window = shown("Framed");
        stands(id, {63, 90, 90, 60});
        CHECK((frame(window) == Pixels{60, 60, 99, 99}));
        world.until([&] { return numbers(id, "_NET_FRAME_EXTENTS") == std::vector<uint32_t>{3, 6, 30, 9}; });
        CHECK((numbers(id, "_KDE_NET_WM_FRAME_STRUT") == std::vector<uint32_t>{3, 6, 30, 9}));
        request(id, position, {30, 30});
        stands(id, {33, 60, 90, 60});
        x.message(id, x.atom("_NET_MOVERESIZE_WINDOW"), XCB_GRAVITY_STATIC | 1 << 8 | 1 << 9, 60, 90);
        stands(id, {60, 90, 90, 60});
        for (const bool tiled : {false, true}) {
            if (tiled) {
                desktop.setTile(window, kengine::LeftEdge | kengine::TopEdge | kengine::BottomEdge);
            } else {
                desktop.setState(window, kengine::Maximised, true);
            }
            const Pixels large{3, 30, tiled ? 141 : 291, 171};
            stands(id, large);
            while (auto *raw = xcb_poll_for_event(x.connection)) {
                free(raw);
            }
            request(id, position | size, {15, 15, 60, 60});
            x.wait<xcb_configure_notify_event_t>(XCB_CONFIGURE_NOTIFY, [&](const auto &event) {
                return event.window == id && event.response_type & 0x80 && event.x == large.x && event.y == large.y && event.width == large.width && event.height == large.height;
            });
            CHECK(now(id) == large);
        }
        desktop.setState(window, kengine::FullScreen, true);
        world.until([&] { return numbers(id, "_NET_FRAME_EXTENTS") == std::vector<uint32_t>{0, 0, 0, 0}; });
        gone(id, "Framed");
        const auto centre = wishing(x, "Centred wish", {.at = {60, 60, 90, 60}, .flags = 1, .gravity = XCB_GRAVITY_CENTER, .framed = true});
        shown("Centred wish");
        stands(centre, {59, 70, 90, 60});
        gone(centre, "Centred wish");
        const auto corner = wishing(x, "Corner wish", {.at = {60, 60, 90, 60}, .flags = 1, .gravity = XCB_GRAVITY_SOUTH_EAST, .framed = true});
        shown("Corner wish");
        stands(corner, {54, 51, 90, 60});
        gone(corner, "Corner wish");
        const auto bare = wishing(x, "Bare", {.at = {60, 60, 90, 60}, .flags = 1});
        shown("Bare");
        stands(bare, {60, 60, 90, 60});
        CHECK((numbers(bare, "_NET_FRAME_EXTENTS") == std::vector<uint32_t>{0, 0, 0, 0}));
        gone(bare, "Bare");
    }
    desktop.ownerGone(framer);
}

constexpr std::string_view utf8 = "text/plain;charset=utf-8";
constexpr uint32_t selectionSeat = 2;
constexpr uint32_t selectionSource = 3;

uint32_t offer(World &world, kdp::Channel &peer, uint32_t kind)
{
    uint32_t found = 0;
    world.until([&] {
        CHECK(peer.receive());
        while (auto event = peer.next()) {
            if (event->object() == selectionSeat && event->opcode() == kdp::SeatEvent::selection) {
                uint32_t changed = 0;
                uint32_t number = 0;
                std::string_view types;
                CHECK(event->read(changed) && event->read(number) && event->read(types) && event->done());
                if (changed == kind && number) {
                    CHECK(types.starts_with(utf8));
                    found = number;
                }
            }
        }
        return found != 0;
    });
    return found;
}

void property(X &x, xcb_window_t window, xcb_atom_t name, xcb_atom_t type, uint8_t format, uint32_t length, const void *bytes)
{
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, window, name, type, format, length, bytes);
    xcb_flush(x.connection);
}

void selectionReply(X &x, const xcb_selection_request_event_t &request)
{
    xcb_selection_notify_event_t event{};
    event.response_type = XCB_SELECTION_NOTIFY;
    event.time = request.time;
    event.requestor = request.requestor;
    event.selection = request.selection;
    event.target = request.target;
    event.property = request.property;
    xcb_send_event(x.connection, false, request.requestor, 0, reinterpret_cast<const char *>(&event));
    xcb_flush(x.connection);
}

void readPipe(int pipe, std::string &bytes, bool &eof)
{
    char part[16384];
    for (;;) {
        const ssize_t count = read(pipe, part, sizeof(part));
        if (count <= 0) {
            CHECK(count == 0 || errno == EAGAIN);
            eof = count == 0;
            return;
        }
        bytes.append(part, count);
    }
}

void fromX(World &world, X &x, kdp::Channel &peer, uint32_t kind, xcb_atom_t selection, std::string_view payload)
{
    const auto owner = x.make(0, 0, 1, 1);
    const auto targets = x.atom("TARGETS");
    const auto unicode = x.atom("UTF8_STRING");
    xcb_set_selection_owner(x.connection, owner, selection, XCB_CURRENT_TIME);
    xcb_flush(x.connection);
    const auto request = [&](xcb_atom_t target) {
        return x.wait<xcb_selection_request_event_t>(XCB_SELECTION_REQUEST, [&](const auto &event) {
            return event.selection == selection && event.owner == owner && event.target == target;
        });
    };
    const auto list = request(targets);
    property(x, list.requestor, list.property, XCB_ATOM_ATOM, 32, 1, &unicode);
    selectionReply(x, list);
    const uint32_t number = offer(world, peer, kind);

    int pipe[2];
    CHECK(pipe2(pipe, O_CLOEXEC | O_NONBLOCK) == 0);
    kdp::UniqueFd sink(pipe[0]);
    kdp::seat::receive(peer, selectionSeat, kind, number, utf8, kdp::UniqueFd(pipe[1]));
    CHECK(peer.flush());
    const auto text = request(unicode);
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(x.connection, text.requestor, XCB_CW_EVENT_MASK, &events);
    const uint32_t length = payload.size();
    property(x, text.requestor, text.property, x.atom("INCR"), 32, 1, &length);
    selectionReply(x, text);

    std::string received;
    bool eof = false;
    auto deleted = [&](const std::source_location &location = std::source_location::current()) {
        world.until([&] {
            readPipe(sink.get(), received, eof);
            return x.take<xcb_property_notify_event_t>(XCB_PROPERTY_NOTIFY, [&](const auto &event) {
                return event.window == text.requestor && event.atom == text.property && event.state == XCB_PROPERTY_DELETE;
            });
        }, location);
    };
    deleted();
    const auto transient = window(x, "While X selection is stalled");
    world.until([&] { return world.watch.title("While X selection is stalled") != 0; });
    xcb_destroy_window(x.connection, transient);
    for (size_t offset = 0; offset < payload.size();) {
        const size_t count = std::min(size_t{32768}, payload.size() - offset);
        property(x, text.requestor, text.property, unicode, 8, count, payload.data() + offset);
        deleted();
        offset += count;
    }
    property(x, text.requestor, text.property, unicode, 8, 0, nullptr);
    world.until([&] {
        readPipe(sink.get(), received, eof);
        return eof;
    });
    CHECK(received == payload);
    xcb_destroy_window(x.connection, owner);
    xcb_flush(x.connection);
}

void toX(World &world, X &x, kdp::Channel &peer, uint32_t kind, xcb_atom_t selection, uint32_t source, std::string_view payload)
{
    const std::string_view original = payload;
    kdp::connection::create_source(peer, 1, source);
    kdp::source::add_type(peer, source, utf8);
    kdp::seat::set_selection(peer, selectionSeat, kind, 0, source);
    CHECK(peer.flush());
    const auto manager = x.owner(x.atom("WM_S0"));
    world.until([&] { return x.owner(selection) == manager; });
    const auto requestor = x.make(0, 0, 1, 1);
    const auto name = x.atom("TEST_SELECTION");
    const auto unicode = x.atom("UTF8_STRING");
    const auto targets = x.atom("TARGETS");
    const auto convert = [&](xcb_atom_t target) {
        xcb_convert_selection(x.connection, requestor, selection, target, name, XCB_CURRENT_TIME);
        xcb_flush(x.connection);
    };
    const auto notified = [&](xcb_atom_t target) {
        const auto notice = x.wait<xcb_selection_notify_event_t>(XCB_SELECTION_NOTIFY, [&](const auto &event) {
            return event.requestor == requestor && event.target == target && event.selection == selection;
        });
        CHECK(notice.property == name);
    };
    convert(targets);
    notified(targets);
    const auto list = x.property(requestor, name, true);
    CHECK(list && list->type == XCB_ATOM_ATOM && list->format == 32);
    const auto *names = static_cast<const xcb_atom_t *>(xcb_get_property_value(list.get()));
    CHECK(std::find(names, names + list->value_len, unicode) != names + list->value_len);
    convert(unicode);

    kdp::UniqueFd from;
    world.until([&] {
        CHECK(peer.receive());
        while (auto event = peer.next()) {
            if (event->object() == source && event->opcode() == kdp::SourceEvent::send) {
                std::string_view type;
                CHECK(event->read(type) && type == utf8 && event->read(from) && event->done());
            }
        }
        return static_cast<bool>(from);
    });
    CHECK(fcntl(from.get(), F_SETFL, O_NONBLOCK) == 0);
    const auto writePart = [&] {
        if (from) {
            const ssize_t count = write(from.get(), payload.data(), payload.size());
            CHECK(count > 0 || (count < 0 && errno == EAGAIN));
            if (count > 0) {
                payload.remove_prefix(count);
            }
            if (payload.empty()) {
                from = {};
            }
        }
    };
    world.until([&] {
        writePart();
        return x.take<xcb_selection_notify_event_t>(XCB_SELECTION_NOTIFY, [&](const auto &event) {
            return event.requestor == requestor && event.property == name && event.target == unicode;
        });
    });
    const auto header = x.property(requestor, name, true);
    CHECK(header && header->type == x.atom("INCR") && header->format == 32 && header->value_len == 1);
    std::string received;
    bool eof = false;
    while (!eof) {
        world.until([&] {
            writePart();
            return x.take<xcb_property_notify_event_t>(XCB_PROPERTY_NOTIFY, [&](const auto &event) {
                return event.window == requestor && event.atom == name && event.state == XCB_PROPERTY_NEW_VALUE;
            });
        });
        const auto part = x.property(requestor, name, true);
        CHECK(part && part->type == unicode && part->format == 8 && !part->bytes_after);
        const auto *bytes = static_cast<const char *>(xcb_get_property_value(part.get()));
        received.append(bytes, part->value_len);
        eof = part->value_len == 0;
    }
    CHECK(received == original);
    xcb_destroy_window(x.connection, requestor);
    xcb_flush(x.connection);
}

void selections(World &world, X &x)
{
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
    CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), 1));
    kdp::Channel peer{kdp::UniqueFd(pair[1])};
    kdp::connection::hello(peer, 1, 1, "x11-selection-test");
    kdp::connection::get_seat(peer, 1, selectionSeat);
    kdp::seat::watch_selection(peer, selectionSeat, 1);
    CHECK(peer.flush());
    std::string payload(150000, '\0');
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = ' ' + i % 90;
    }
    for (const uint32_t kind : {1u, 2u}) {
        const auto selection = kind == 1 ? x.atom("CLIPBOARD") : static_cast<xcb_atom_t>(XCB_ATOM_PRIMARY);
        fromX(world, x, peer, kind, selection, payload);
        toX(world, x, peer, kind, selection, selectionSource + kind, payload);
    }
}

void restart(World &world, X &x)
{
    const pid_t old = world.child();
    CHECK(old > 0 && kill(old, SIGKILL) == 0);
    world.until([&] {
        free(xcb_poll_for_event(x.connection));
        return xcb_connection_has_error(x.connection) && world.watch.windows.empty() && world.child() == 0;
    });
    {
        X fresh(world);
        CHECK(world.child() > 0 && world.child() != old);
        window(fresh, "After restart");
        world.until([&] { return world.watch.title("After restart"); });
        CHECK(kill(world.child(), SIGTERM) == 0);
        world.until([&] { return world.watch.windows.empty() && world.child() == 0; });
    }
    pid_t stays = 0;
    {
        X last(world);
        window(last, "After termination");
        world.until([&] { return world.watch.title("After termination"); });
        constexpr std::string_view resources = "Xft.dpi:\t100\n";
        xcb_change_property(last.connection, XCB_PROP_MODE_REPLACE, last.root, last.atom("RESOURCE_MANAGER"), XCB_ATOM_STRING, 8, resources.size(), resources.data());
        CHECK(last.property(last.root, last.atom("RESOURCE_MANAGER"))->value_len == resources.size());
        stays = world.child();
    }
    world.until([&] { return world.watch.windows.empty(); });
    const auto end = std::chrono::steady_clock::now() + 300ms;
    while (std::chrono::steady_clock::now() < end) {
        world.turn();
        std::this_thread::sleep_for(5ms);
    }
    CHECK(stays > 0 && world.child() == stays);
    X next(world);
    CHECK(next.property(next.root, next.atom("RESOURCE_MANAGER"))->value_len == 13);
}
}

void announces(World &world, X &x)
{
    const auto listed = [&](xcb_window_t id, std::string_view name) {
        const auto reply = x.property(id, x.atom(name));
        std::vector<xcb_atom_t> values;
        if (reply && reply->type == XCB_ATOM_ATOM && reply->format == 32) {
            const auto *data = static_cast<const xcb_atom_t *>(xcb_get_property_value(reply.get()));
            values.assign(data, data + reply->value_len);
        }
        return values;
    };
    const auto action = [&](std::string_view name) { return x.atom("_NET_WM_ACTION_" + std::string(name)); };
    const auto allows = [&](xcb_window_t id, std::initializer_list<std::string_view> names, const std::source_location &location = std::source_location::current()) {
        std::vector<xcb_atom_t> wanted;
        for (const auto name : names) {
            wanted.push_back(action(name));
        }
        world.until([&] { return listed(id, "_NET_WM_ALLOWED_ACTIONS") == wanted; }, location);
    };
    const auto close = [&](xcb_window_t id) {
        xcb_destroy_window(x.connection, id);
        xcb_flush(x.connection);
    };

    const auto supported = listed(x.root, "_NET_SUPPORTED");
    const std::set<xcb_atom_t> once(supported.begin(), supported.end());
    CHECK(once.size() == supported.size());
    for (const auto name : {"_NET_DESKTOP_LAYOUT", "_NET_WM_ALLOWED_ACTIONS", "_NET_WM_ACTION_CLOSE", "_NET_WM_STATE_SKIP_PAGER", "_NET_STARTUP_ID"}) {
        CHECK(once.contains(x.atom(name)));
    }
    CHECK(!once.contains(x.atom("_NET_WM_STATE_SHADED")));

    const auto id = wishing(x, "Free", {.at = {30, 30, 90, 60}, .flags = 1});
    allows(id, {"MOVE", "RESIZE", "MINIMIZE", "MAXIMIZE_VERT", "MAXIMIZE_HORZ", "FULLSCREEN", "CHANGE_DESKTOP", "CLOSE"});
    setLimits(x, id, {.at = {}, .limits = {90, 60, 90, 60}});
    allows(id, {"MOVE", "MINIMIZE", "FULLSCREEN", "CHANGE_DESKTOP", "CLOSE"});
    setLimits(x, id, {.at = {}, .limits = {90, 120, 90, 60}});
    allows(id, {"MOVE", "RESIZE", "MINIMIZE", "MAXIMIZE_VERT", "MAXIMIZE_HORZ", "FULLSCREEN", "CHANGE_DESKTOP", "CLOSE"});
    const auto state = x.atom("_NET_WM_STATE");
    x.message(id, state, 1, x.atom("_NET_WM_STATE_FULLSCREEN"));
    allows(id, {"MINIMIZE", "FULLSCREEN", "CHANGE_DESKTOP", "CLOSE"});
    x.message(id, state, 0, x.atom("_NET_WM_STATE_FULLSCREEN"));
    allows(id, {"MOVE", "RESIZE", "MINIMIZE", "MAXIMIZE_VERT", "MAXIMIZE_HORZ", "FULLSCREEN", "CHANGE_DESKTOP", "CLOSE"});

    const auto known = world.watch.title("Free");
    CHECK(known != 0);
    const auto has = [&](std::string_view name) {
        const auto states = listed(id, "_NET_WM_STATE");
        return std::ranges::find(states, x.atom(name)) != states.end();
    };
    const auto hints = [&] { return world.watch.windows.at(known).hints & 3u; };
    CHECK(hints() == 0);
    x.message(id, state, 1, x.atom("_KDE_NET_WM_STATE_SKIP_SWITCHER"), x.atom("_NET_WM_STATE_SKIP_PAGER"));
    world.until([&] { return hints() == 2 && has("_KDE_NET_WM_STATE_SKIP_SWITCHER") && has("_NET_WM_STATE_SKIP_PAGER"); });
    CHECK(!has("_NET_WM_STATE_SKIP_TASKBAR"));
    x.message(id, state, 2, x.atom("_KDE_NET_WM_STATE_SKIP_SWITCHER"), x.atom("_NET_WM_STATE_SKIP_TASKBAR"));
    world.until([&] { return hints() == 1 && !has("_KDE_NET_WM_STATE_SKIP_SWITCHER") && has("_NET_WM_STATE_SKIP_TASKBAR"); });
    CHECK(has("_NET_WM_STATE_SKIP_PAGER"));
    x.message(id, state, 1, x.atom("_NET_WM_STATE_STAYS_ON_TOP"));
    world.until([&] { return has("_NET_WM_STATE_ABOVE") && world.watch.windows.at(known).states & 16384; });

    const auto tool = x.make(30, 30, 90, 60);
    const auto kind = x.atom("_NET_WM_WINDOW_TYPE");
    const auto toolbar = x.atom("_NET_WM_WINDOW_TYPE_TOOLBAR");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, tool, kind, XCB_ATOM_ATOM, 32, 1, &toolbar);
    x.map(tool);
    allows(tool, {"MOVE", "CHANGE_DESKTOP"});
    const auto utility = x.atom("_NET_WM_WINDOW_TYPE_UTILITY");
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, tool, kind, XCB_ATOM_ATOM, 32, 1, &utility);
    allows(tool, {"MOVE", "RESIZE", "MAXIMIZE_VERT", "MAXIMIZE_HORZ", "CHANGE_DESKTOP", "CLOSE"});
    close(tool);
    close(id);
    world.until([&] { return !world.watch.title("Free"); });
}

void legacyIcons(World &world, X &x)
{
    const auto id = x.make(0, 0, 96, 72);
    const auto name = x.atom("_NET_WM_NAME");
    const auto utf8 = x.atom("UTF8_STRING");
    constexpr char title[] = "Legacy icon";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, name, utf8, 8, sizeof(title) - 1, title);
    x.map(id);
    world.until([&] { return world.watch.title("Legacy icon") != 0; });
    auto known = world.watch.title("Legacy icon");
    world.until([&] { return !world.watch.windows.at(known).icon.pictures; });

    const auto content = xcb_generate_id(x.connection);
    const auto mask = xcb_generate_id(x.connection);
    xcb_create_pixmap(x.connection, 24, content, x.root, 32, 32);
    xcb_create_pixmap(x.connection, 1, mask, x.root, 32, 32);
    const auto paint = [&](xcb_pixmap_t on, uint32_t colour, const xcb_rectangle_t &where) {
        const auto pen = xcb_generate_id(x.connection);
        xcb_create_gc(x.connection, pen, on, XCB_GC_FOREGROUND, &colour);
        xcb_poly_fill_rectangle(x.connection, on, pen, 1, &where);
        xcb_free_gc(x.connection, pen);
    };
    paint(content, 0x00ff8000, {0, 0, 32, 32});
    paint(mask, 0, {0, 0, 32, 32});
    paint(mask, 1, {0, 0, 16, 32});

    const auto hints = x.atom("WM_HINTS");
    uint32_t words[8] = {0};
    words[0] = 4;
    words[3] = content;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, hints, hints, 32, 8, words);
    xcb_flush(x.connection);
    const auto point = [&](uint32_t column, uint32_t row) {
        uint32_t value = 0;
        const auto &shown = world.watch.windows.at(known).icon.pictures;
        if (!shown || shown->sizes.size() != 1 || shown->sizes[0].width != 32 || shown->sizes[0].height != 32) {
            return value;
        }
        CHECK(pread(shown->memory.get(), &value, sizeof(value), (row * 32 + column) * 4) == sizeof(value));
        return value;
    };
    world.until([&] {
        const auto &shown = world.watch.windows.at(known).icon.pictures;
        return shown && shown->sizes.size() == 1 && shown->sizes[0].width == 32 && shown->sizes[0].height == 32;
    });
    CHECK(point(0, 0) == 0xffff8000);
    CHECK(point(31, 0) == 0xffff8000);

    words[0] = 4 | 32;
    words[7] = mask;
    words[3] = content;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, hints, hints, 32, 8, words);
    xcb_flush(x.connection);
    world.until([&] { return point(31, 0) == 0 && point(0, 0) == 0xffff8000; });
    CHECK(point(31, 0) == 0x00000000);

    std::vector<uint32_t> icon{16, 16};
    icon.resize(icon.size() + 16 * 16, 0xff102030);
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 32, icon.size(), icon.data());
    xcb_flush(x.connection);
    world.until([&] {
        const auto &shown = world.watch.windows.at(known).icon.pictures;
        return shown && shown->sizes.size() == 1 && shown->sizes[0].width == 16 && shown->sizes[0].height == 16;
    });
    uint32_t pixel = 0;
    CHECK(pread(world.watch.windows.at(known).icon.pictures->memory.get(), &pixel, sizeof(pixel), 0) == sizeof(pixel));
    CHECK(pixel == 0xff102030);

    xcb_delete_property(x.connection, id, x.atom("_NET_WM_ICON"));
    xcb_flush(x.connection);
    world.until([&] {
        const auto &shown = world.watch.windows.at(known).icon.pictures;
        return shown && shown->sizes.size() == 1 && shown->sizes[0].width == 32 && shown->sizes[0].height == 32;
    });
    CHECK(point(0, 0) == 0xffff8000);
    CHECK(point(31, 0) == 0x00000000);

    xcb_unmap_window(x.connection, id);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.title("Legacy icon") == 0; });
    x.map(id);
    world.until([&] { return world.watch.title("Legacy icon") != 0; });
    known = world.watch.title("Legacy icon");
    world.until([&] { return point(31, 0) == 0 && point(0, 0) == 0xffff8000; });

    words[0] = 0;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, hints, hints, 32, 8, words);
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.windows.at(known).icon.pictures; });

    xcb_destroy_window(x.connection, id);
    xcb_free_pixmap(x.connection, content);
    xcb_free_pixmap(x.connection, mask);
    xcb_flush(x.connection);
    world.until([&] { return world.watch.title("Legacy icon") == 0; });
}

void pointers(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    const auto over = [&](std::string_view title, xcb_window_t id, const std::array<uint8_t, 4> &color, const std::source_location &location = std::source_location::current()) {
        world.until([&] { return title.empty() || world.watch.title(title) != 0; }, location);
        int across = 0;
        int along = 0;
        desktop.pointerPlaced(world.time, 0, 0);
        world.until([&] {
            const auto place = x.geometry(id);
            across = place->x + 40;
            along = place->y + 30;
            desktop.pointerPlaced(world.time, (static_cast<float>(across) + 0.5f) / 300, (static_cast<float>(along) + 0.5f) / 210);
            return world.screen.pixel(across, along) == color && world.screen.pixel(across + 30, along + 30) == color;
        }, location);
        CHECK(world.screen.pixel(across + 34, along + 10) != color);
    };
    const auto first = window(x, "Pointed");
    over("Pointed", first, {0xff, 0, 0, 0xff});

    const auto popup = x.make(200, 120, 90, 80, true);
    x.map(popup);
    over({}, popup, {0xff, 0, 0, 0xff});
    xcb_destroy_window(x.connection, popup);

    std::ofstream(world.directory.path + "/kcminputrc") << "[Mouse]\ncursorTheme=other\n";
    const auto second = window(x, "Pointed again");
    over("Pointed again", second, {0, 0xff, 0, 0xff});

    const auto known = world.watch.title("Pointed again");
    const auto focus = [&] {
        Reply<xcb_get_input_focus_reply_t> reply(xcb_get_input_focus_reply(x.connection, xcb_get_input_focus(x.connection), nullptr), free);
        return reply ? reply->focus : 0;
    };
    const auto active = [&] {
        const auto reply = x.property(x.root, x.atom("_NET_ACTIVE_WINDOW"));
        return reply && xcb_get_property_value_length(reply.get()) == 4 ? *static_cast<xcb_window_t *>(xcb_get_property_value(reply.get())) : 0;
    };
    const auto pressed = [&](uint8_t code) {
        return x.take<xcb_key_press_event_t>(XCB_KEY_PRESS, [&](const auto &event) { return event.event == second && event.detail == code + 8; });
    };
    world.until([&] { return desktop.focused() == known && focus() == second && active() == second; });
    Framer menu;
    desktop.holdKeys(menu, kengine::KeyHold::Everything);
    desktop.key(world.time, KEY_A, true);
    desktop.key(world.time, KEY_A, false);
    desktop.holdKeys(menu, kengine::KeyHold::None);
    desktop.key(world.time, KEY_B, true);
    desktop.key(world.time, KEY_B, false);
    bool other = false;
    world.until([&] {
        CHECK(focus() == second && active() == second);
        return x.take<xcb_key_press_event_t>(XCB_KEY_PRESS, [&](const auto &event) {
            other = other || event.detail == KEY_A + 8;
            return event.detail == KEY_B + 8;
        });
    });
    CHECK(!other && !pressed(KEY_A));
    xcb_destroy_window(x.connection, second);
    xcb_flush(x.connection);
    world.until([&] { return focus() == first && active() == first; });
    std::vector<kengine::WindowId> open;
    for (const auto &[id, info] : world.watch.windows) {
        open.push_back(id);
    }
    for (const auto id : open) {
        desktop.setState(id, kengine::Minimised, true);
    }
    const auto parked = [&] {
        const auto now = focus();
        return now > XCB_INPUT_FOCUS_POINTER_ROOT && now != x.root && now != first;
    };
    world.until([&] { return !desktop.focused() && parked() && active() == XCB_WINDOW_NONE; });
    for (const xcb_window_t nowhere : {xcb_window_t{XCB_WINDOW_NONE}, xcb_window_t{XCB_INPUT_FOCUS_POINTER_ROOT}, x.root}) {
        xcb_set_input_focus(x.connection, XCB_INPUT_FOCUS_POINTER_ROOT, nowhere, XCB_CURRENT_TIME);
        xcb_flush(x.connection);
        CHECK(focus() == nowhere || parked());
        world.until(parked);
    }
    for (const auto id : open) {
        desktop.setState(id, kengine::Minimised, false);
    }
    xcb_destroy_window(x.connection, first);
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.title("Pointed"); });
}

bool down(X &x, uint32_t key)
{
    const Reply<xcb_query_keymap_reply_t> reply(xcb_query_keymap_reply(x.connection, xcb_query_keymap(x.connection), nullptr), free);
    CHECK(reply);
    return reply->keys[(key + 8) / 8] >> (key + 8) % 8 & 1;
}

void overhears(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    auto &input = world.screen.input();
    const auto open = [&](const char *title) {
        const auto id = window(x, title);
        world.until([&] { return world.watch.title(title) && desktop.focused() == world.watch.title(title); });
        return id;
    };
    std::vector<kengine::WindowId> others;
    for (const auto &[id, info] : world.watch.windows) {
        others.push_back(id);
        desktop.setState(id, kengine::Minimised, true);
    }
    world.until([&] { return !desktop.focused(); });
    const auto closed = open("Closed with a key held");
    input.keyChanged(world.time, KEY_LEFTALT, true);
    input.keyChanged(world.time, KEY_F4, true);
    world.until([&] { return down(x, KEY_LEFTALT) && down(x, KEY_F4); });
    xcb_destroy_window(x.connection, closed);
    xcb_flush(x.connection);
    world.until([&] { return !desktop.focused() && !down(x, KEY_LEFTALT) && !down(x, KEY_F4); });
    input.keyChanged(world.time, KEY_F4, false);
    input.keyChanged(world.time, KEY_LEFTALT, false);

    struct Event {
        bool pressed = false;
        uint32_t code = 0;
        uint32_t state = 0;
        bool operator==(const Event &) const = default;
    };
    std::vector<Event> events;
    const auto listen = [&] {
        while (auto *raw = xcb_poll_for_event(x.connection)) {
            const Reply<xcb_generic_event_t> event(raw, free);
            const uint8_t kind = raw->response_type & 0x7f;
            if (kind == XCB_KEY_PRESS || kind == XCB_KEY_RELEASE || kind == XCB_BUTTON_PRESS || kind == XCB_BUTTON_RELEASE) {
                const auto &key = *reinterpret_cast<const xcb_key_press_event_t *>(raw);
                events.push_back({kind == XCB_KEY_PRESS || kind == XCB_BUTTON_PRESS, key.detail, key.state & 0xffu});
            }
        }
    };
    const auto tap = [&](uint32_t key) {
        input.keyChanged(world.time, key, true);
        input.keyChanged(world.time, key, false);
    };
    for (const uint32_t key : {KEY_A, KEY_D, KEY_F9}) {
        xcb_grab_key(x.connection, 0, x.root, XCB_MOD_MASK_ANY, static_cast<xcb_keycode_t>(key + 8), XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
    }
    constexpr uint8_t sideButton = 8;
    xcb_grab_button(x.connection, 0, x.root, XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, XCB_NONE,
                    XCB_NONE, sideButton, XCB_MOD_MASK_ANY);
    Reply<xcb_get_input_focus_reply_t>(xcb_get_input_focus_reply(x.connection, xcb_get_input_focus(x.connection), nullptr), free);
    listen();
    events.clear();
    tap(KEY_A);
    input.keyChanged(world.time, KEY_LEFTCTRL, true);
    tap(KEY_D);
    input.keyChanged(world.time, KEY_LEFTCTRL, false);
    tap(KEY_F9);
    world.until([&] {
        listen();
        return events.size() >= 4;
    });
    constexpr uint32_t control = XCB_MOD_MASK_CONTROL;
    CHECK((events == std::vector<Event>{{true, KEY_D + 8, control}, {false, KEY_D + 8, control}, {true, KEY_F9 + 8, 0}, {false, KEY_F9 + 8, 0}}));

    const auto choose = [&](const char *text, const std::vector<Event> &wanted) {
        std::ofstream(world.directory.path + "/kwinrc") << text;
        std::vector<Event> last;
        world.until([&] {
            events.clear();
            tap(KEY_A);
            desktop.pointerButton(world.time, BTN_SIDE, true);
            desktop.pointerButton(world.time, BTN_SIDE, false);
            input.keyChanged(world.time, KEY_LEFTCTRL, true);
            tap(KEY_D);
            input.keyChanged(world.time, KEY_LEFTCTRL, false);
            const auto patience = std::chrono::steady_clock::now() + 100ms;
            while (std::chrono::steady_clock::now() < patience && !(events.size() >= 2 && events.back() == Event{false, KEY_D + 8, control})) {
                world.turn();
                listen();
                std::this_thread::sleep_for(1ms);
            }
            last = events;
            return last == wanted;
        });
    };
    const std::vector<Event> combination{{true, KEY_D + 8, control}, {false, KEY_D + 8, control}};
    choose("[Xwayland]\nXwaylandEavesdrops=All\nXwaylandEavesdropsMouse=true\n",
           {{true, KEY_A + 8, 0}, {false, KEY_A + 8, 0}, {true, sideButton, 0}, {false, sideButton, 0}, combination[0], combination[1]});
    choose("[Xwayland]\nXwaylandEavesdrops=combinations\n", combination);
    choose("[Xwayland]\nXwaylandEavesdrops=None\nXwaylandEavesdropsMouse=true\n", {});
    std::filesystem::remove(world.directory.path + "/kwinrc");
    xcb_ungrab_key(x.connection, XCB_GRAB_ANY, x.root, XCB_MOD_MASK_ANY);
    xcb_ungrab_button(x.connection, XCB_BUTTON_INDEX_ANY, x.root, XCB_MOD_MASK_ANY);
    xcb_flush(x.connection);

    world.until([&] {
        tap(KEY_F9);
        input.keyChanged(world.time, KEY_F9, true);
        world.turn();
        std::this_thread::sleep_for(5ms);
        const bool heard = down(x, KEY_F9);
        input.keyChanged(world.time, KEY_F9, false);
        return heard;
    });
    input.keyChanged(world.time, KEY_F9, true);
    input.keyChanged(world.time, KEY_LEFTSHIFT, true);
    world.until([&] { return down(x, KEY_F9) && down(x, KEY_LEFTSHIFT); });
    const auto typed = open("Typed into");
    input.keyChanged(world.time, KEY_F9, false);
    input.keyChanged(world.time, KEY_LEFTSHIFT, false);
    world.until([&] { return !down(x, KEY_F9) && !down(x, KEY_LEFTSHIFT); });
    listen();
    tap(KEY_F9);
    x.wait<xcb_key_press_event_t>(XCB_KEY_PRESS, [&](const auto &event) { return event.detail == KEY_F9 + 8; });
    events.clear();
    tap(KEY_F9);
    tap(KEY_A);
    world.until([&] {
        listen();
        return !events.empty() && events.back().code == KEY_A + 8;
    });
    CHECK(std::ranges::count(events, KEY_F9 + 8u, &Event::code) == 1);
    xcb_destroy_window(x.connection, typed);
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.title("Typed into"); });
    input.keyChanged(world.time, KEY_F9, true);
    world.until([&] { return down(x, KEY_F9); });
    input.keyChanged(world.time, KEY_F9, false);
    world.until([&] { return !down(x, KEY_F9); });
    for (const auto id : others) {
        desktop.setState(id, kengine::Minimised, false);
    }
}

void ruled(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    const std::string file = world.directory.path + "/kwinrulesrc";
    CHECK(bool(std::ofstream(file) << "[General]\nrules=a,b\n[a]\nwmclass=instance ExampleEditor\nwmclassmatch=1\nwmclasscomplete=true\nwindowrole=chosen\n"
                                      "windowrolematch=1\npositionrule=3\nposition=30,24\nsizerule=3\nsize=80,64\naboverule=2\nabove=true\n"
                                      "[b]\nclientmachine=elsewhere\nclientmachinematch=1\nbelowrule=2\nbelow=true\n"));
    desktop.setRules(kengine::RuleBook::read(kengine::Settings::read({file})));
    std::filesystem::remove(file);
    const auto open = [&](std::string_view title, std::string_view role, std::string_view machine) {
        const auto id = x.make(0, 0, 96, 72);
        const auto text = [&](xcb_atom_t name, std::string_view value) {
            xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, name, XCB_ATOM_STRING, 8, static_cast<uint32_t>(value.size()), value.data());
        };
        text(XCB_ATOM_WM_NAME, title);
        text(XCB_ATOM_WM_CLASS, std::string_view("instance\0ExampleEditor", 23));
        text(x.atom("WM_WINDOW_ROLE"), role);
        text(XCB_ATOM_WM_CLIENT_MACHINE, machine);
        x.map(id);
        xcb_flush(x.connection);
        world.until([&] {
            const auto known = world.watch.title(title);
            return known && desktop.place(known);
        });
        return std::pair{id, world.watch.title(title)};
    };
    const auto [chosen, first] = open("Chosen", "chosen", "here");
    const auto [plain, second] = open("Plain", "other", "elsewhere");
    const auto &info = world.watch.windows;
    CHECK((info.at(first).identity == kengine::WindowClass{"instance", "ExampleEditor", "chosen", "here"}));
    CHECK((info.at(second).identity == kengine::WindowClass{"instance", "ExampleEditor", "other", "elsewhere"}));
    CHECK((info.at(first).states & kengine::anyKeeping) == kengine::KeptAbove && (info.at(second).states & kengine::anyKeeping) == kengine::KeptBelow);
    const kengine::Rect &frame = info.at(first).place;
    CHECK(std::abs(frame.x - 30) < 0.01f && std::abs(frame.y - 24) < 0.01f && std::abs(frame.width - 80) < 1 && std::abs(frame.height - 64) < 1);
    const auto inside = desktop.place(first);
    const auto own = x.geometry(chosen);
    CHECK(own && inside && std::abs(own->width - inside->width * 1.5f) <= 1 && std::abs(own->height - inside->height * 1.5f) <= 1);

    constexpr std::string_view role = "chosen";
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, plain, x.atom("WM_WINDOW_ROLE"), XCB_ATOM_STRING, 8, role.size(), role.data());
    xcb_flush(x.connection);
    world.until([&, known = second] { return world.watch.windows.at(known).identity.role == "chosen" && world.watch.windows.at(known).states & kengine::KeptAbove; });
    desktop.setRules({});
    for (const auto id : {chosen, plain}) {
        xcb_destroy_window(x.connection, id);
    }
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.title("Chosen") && !world.watch.title("Plain"); });
}

void folds(World &world, X &x)
{
    using Color = std::array<uint8_t, 4>;
    constexpr Color orange{0xe0, 0x90, 0x10, 0xff};
    constexpr Color blue{0x20, 0x40, 0xc0, 0xff};
    constexpr uint32_t orangePixel = 0xe09010;
    constexpr uint32_t bluePixel = 0x2040c0;
    auto &desktop = world.engine.desktop();
    const auto id = window(x, "Folding");
    world.until([&] { return world.watch.title("Folding") != 0; });
    const auto known = world.watch.title("Folding");
    const auto place = desktop.place(known);
    CHECK(place);
    const auto shows = [&](const Color &color) {
        return world.screen.pixel(static_cast<uint32_t>(std::lround((place->x + 20) * 1.5f)), static_cast<uint32_t>(std::lround((place->y + 20) * 1.5f))) == color;
    };
    const auto small = [&] { return bool(world.watch.windows.at(known).states & kengine::Minimised); };
    const auto rest = [&](int milliseconds) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        while (std::chrono::steady_clock::now() < end) {
            world.turn();
            std::this_thread::sleep_for(1ms);
        }
    };
    const auto fold = [&] {
        desktop.setState(known, kengine::Minimised, true);
        x.wait<xcb_unmap_notify_event_t>(XCB_UNMAP_NOTIFY, [&](const auto &event) { return event.window == id; });
    };
    const auto stateOf = [&] {
        const auto reply = x.property(id, x.atom("WM_STATE"));
        return reply && reply->value_len == 2 ? static_cast<const uint32_t *>(xcb_get_property_value(reply.get()))[0] : 0;
    };
    desktop.pointerPlaced(world.time, 0, 0);
    xcb_change_window_attributes(x.connection, id, XCB_CW_BACK_PIXEL, &orangePixel);
    xcb_clear_area(x.connection, 0, id, 0, 0, 0, 0);
    xcb_flush(x.connection);
    world.until([&] { return shows(orange) && desktop.focused() == known; });

    fold();
    world.until([&] { return small() && !shows(orange) && stateOf() == 3; });
    rest(60);
    CHECK(world.watch.windows.contains(known) && small());
    xcb_change_window_attributes(x.connection, id, XCB_CW_BACK_PIXEL, &bluePixel);
    x.map(id);
    x.wait<xcb_map_notify_event_t>(XCB_MAP_NOTIFY, [&](const auto &event) { return event.window == id; });
    world.until([&] { return !small() && shows(blue) && stateOf() == 1; });
    CHECK(desktop.focused() != known);

    fold();
    desktop.activate(known);
    x.wait<xcb_map_notify_event_t>(XCB_MAP_NOTIFY, [&](const auto &event) { return event.window == id; });
    world.until([&] { return !small() && shows(blue) && stateOf() == 1; });
    CHECK(desktop.focused() == known);
    rest(100);
    world.screen.input().keyChanged(world.time, KEY_A, true);
    world.screen.input().keyChanged(world.time, KEY_A, false);
    x.wait<xcb_key_press_event_t>(XCB_KEY_PRESS, [&](const auto &event) { return event.event == id; });

    for (int i = 0; i < 24; ++i) {
        desktop.setState(known, kengine::Minimised, i % 2 == 0);
        rest(i % 5);
    }
    world.until([&] { return !small() && shows(blue); });
    rest(60);
    CHECK(world.watch.windows.contains(known) && !small() && shows(blue) && stateOf() == 1);

    fold();
    x.withdraw(id);
    world.until([&] { return !world.watch.windows.contains(known); });
    x.map(id);
    world.until([&] { return world.watch.title("Folding") != 0 && shows(blue); });
    const auto again = world.watch.title("Folding");
    CHECK(again != known);
    x.withdraw(id);
    desktop.setState(again, kengine::Minimised, true);
    world.until([&] { return !world.watch.windows.contains(again); });
    xcb_destroy_window(x.connection, id);
    xcb_flush(x.connection);
}

void politely(World &world, X &x)
{
    auto &desktop = world.engine.desktop();
    const auto open = [&](std::string_view title, std::string_view name, std::optional<uint32_t> time) {
        const auto id = x.make(0, 0, 60, 48);
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_NAME"), x.atom("UTF8_STRING"), 8, title.size(), title.data());
        const std::string both = std::string(name) + '\0' + std::string(name) + '\0';
        xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, both.size(), both.data());
        if (time) {
            xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, id, x.atom("_NET_WM_USER_TIME"), XCB_ATOM_CARDINAL, 32, 1, &*time);
        }
        x.map(id);
        world.until([&] { return world.watch.title(title) != 0 && std::ranges::find(world.watch.stack, world.watch.title(title)) != world.watch.stack.end(); });
        return id;
    };
    const auto calls = [&](std::string_view title) { return bool(world.watch.windows.at(world.watch.title(title)).states & kengine::DemandsAttention); };
    const uint32_t now = kengine::activationTimestamp();
    const auto used = open("Used", "used", now);
    CHECK(desktop.focused() == world.watch.title("Used"));
    const auto silent = open("Silent", "silent", 0);
    CHECK(desktop.focused() == world.watch.title("Used") && calls("Silent") && world.watch.stack.back() == world.watch.title("Used"));
    const auto late = open("Late", "late", now - 100);
    CHECK(desktop.focused() == world.watch.title("Used") && calls("Late"));
    const auto plain = open("Plain", "plain", std::nullopt);
    CHECK(desktop.focused() == world.watch.title("Plain") && !calls("Plain"));
    x.message(late, x.atom("_NET_ACTIVE_WINDOW"), 1, now - 50);
    x.message(silent, x.atom("_NET_ACTIVE_WINDOW"), 2, 0);
    world.until([&] { return desktop.focused() == world.watch.title("Silent"); });
    CHECK(!calls("Silent") && calls("Late"));
    const uint32_t soon = kengine::activationTimestamp() + 5000;
    xcb_change_property(x.connection, XCB_PROP_MODE_REPLACE, late, x.atom("_NET_WM_USER_TIME"), XCB_ATOM_CARDINAL, 32, 1, &soon);
    x.message(late, x.atom("_NET_ACTIVE_WINDOW"), 1, 0);
    world.until([&] { return desktop.focused() == world.watch.title("Late"); });
    for (const auto id : {used, silent, late, plain}) {
        xcb_destroy_window(x.connection, id);
    }
    xcb_flush(x.connection);
    world.until([&] { return !world.watch.title("Used") && !world.watch.title("Silent") && !world.watch.title("Late") && !world.watch.title("Plain"); });
}

void mainScreen(World &world, X &x)
{
    const auto primary = [&] {
        const Reply<xcb_randr_get_output_primary_reply_t> chosen(xcb_randr_get_output_primary_reply(x.connection, xcb_randr_get_output_primary(x.connection, x.root), nullptr), free);
        if (!chosen || !chosen->output) {
            return std::string();
        }
        const Reply<xcb_randr_get_output_info_reply_t> info(xcb_randr_get_output_info_reply(x.connection, xcb_randr_get_output_info(x.connection, chosen->output, 0), nullptr), free);
        return info ? std::string(reinterpret_cast<const char *>(xcb_randr_get_output_info_name(info.get())), info->name_len) : std::string();
    };
    std::vector<std::string> names;
    for (const auto &[name, screen] : world.engine.desktop().screens()) {
        names.push_back(screen.connector);
    }
    CHECK(names.size() == 1);
    world.until([&] { return primary() == names.at(0); });
    world.screen.plugBeside({200, 100, 60000});
    world.until([&] { return world.engine.desktop().screens().size() == 2; });
    names.push_back(world.engine.desktop().screens().rbegin()->second.connector);
    const auto order = [&](uint32_t first, uint32_t second) {
        bool done = false;
        world.engine.server().panels().keeper()->applyPanels({{.name = 1, .state = {.enabled = true, .x = 0, .y = 0, .priority = first}}, {.name = 2, .state = {.enabled = true, .x = 300, .y = 0, .priority = second}}},
                                 [&](bool good) { done = good; });
        world.until([&] { return done; });
    };
    order(1, 0);
    world.until([&] { return primary() == names.at(1); });
    order(0, 1);
    world.until([&] { return primary() == names.at(0); });
    order(1, 0);
    world.until([&] { return primary() == names.at(1); });
    world.screen.unplugBeside();
    world.until([&] { return primary() == names.at(0); });
}

int main()
{
    std::signal(SIGPIPE, SIG_IGN);
    World world;
    X x(world);
    windows(world, x);
    places(world, x);
    announces(world, x);
    legacyIcons(world, x);
    folds(world, x);
    politely(world, x);
    pointers(world, x);
    overhears(world, x);
    hangs(world, x);
    ruled(world, x);
    processes(world, x);
    selections(world, x);
    restart(world, x);
    X desktopClient(world);
    desktops(world, desktopClient);
    mainScreen(world, desktopClient);
    return check::failures ? 1 : 0;
}
