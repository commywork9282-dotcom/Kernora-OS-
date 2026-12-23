// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "programs.h"

#include <org-kde-plasma-virtual-desktop-client.h>
#include <plasma-shell-client.h>
#include <plasma-window-management-client.h>
#include <wlr-layer-shell-unstable-v1-client.h>
#include <xdg-shell-client.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <poll.h>
#include <source_location>
#include <string>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using namespace std::chrono_literals;

void check(bool ok, const char *what, const std::source_location &at)
{
    if (!ok) {
        std::fprintf(stderr, "%s:%u: %s\n", at.file_name(), at.line(), what);
        std::exit(1);
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, std::source_location::current())

struct Folder {
    Folder()
    {
        std::string pattern = "/tmp/kdp-shell-XXXXXX";
        CHECK(mkdtemp(pattern.data()));
        path = pattern;
    }
    ~Folder()
    {
        fs::remove_all(path);
    }
    fs::path path;
};

struct Row {
    org_kde_plasma_window *proxy = nullptr;
    std::string uuid;
    std::string title;
    std::string app;
    std::string icon;
    std::string space;
    uint32_t state = 0;
    uint32_t process = 0;
    int32_t x = 0;
    int32_t y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    bool ready = false;
    bool gone = false;
};

struct Client {
    Client()
        : display(wl_display_connect(nullptr))
    {
        CHECK(display);
        registry = wl_display_get_registry(display);
        static const wl_registry_listener listener = {
            [](void *data, wl_registry *, uint32_t name, const char *interface, uint32_t version) {
                static_cast<Client *>(data)->globals[interface] = {name, version};
            },
            [](void *, wl_registry *, uint32_t) {
            },
        };
        wl_registry_add_listener(registry, &listener, this);
        sync();
        compositor = bind<wl_compositor>(wl_compositor_interface);
        shm = bind<wl_shm>(wl_shm_interface);
        base = bind<xdg_wm_base>(xdg_wm_base_interface);
        layers = bind<zwlr_layer_shell_v1>(zwlr_layer_shell_v1_interface);
        plasma = bind<org_kde_plasma_shell>(org_kde_plasma_shell_interface);
    }
    template<typename Proxy>
    Proxy *bind(const wl_interface &interface)
    {
        const auto at = globals.find(interface.name);
        return at == globals.end() ? nullptr
                                   : static_cast<Proxy *>(wl_registry_bind(registry, at->second.first, &interface, std::min(at->second.second, static_cast<uint32_t>(interface.version))));
    }
    void sync()
    {
        CHECK(wl_display_roundtrip(display) >= 0);
    }
    void until(const std::function<bool()> &condition, const std::source_location &at = std::source_location::current())
    {
        const auto end = std::chrono::steady_clock::now() + 3s;
        while (!condition()) {
            check(std::chrono::steady_clock::now() < end, "timed out", at);
            sync();
            usleep(2000);
        }
    }
    wl_buffer *picture(int width, int height)
    {
        const int file = memfd_create("picture", MFD_CLOEXEC);
        CHECK(file >= 0 && ftruncate(file, width * height * 4) == 0);
        wl_shm_pool *pool = wl_shm_create_pool(shm, file, width * height * 4);
        wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, WL_SHM_FORMAT_XRGB8888);
        wl_shm_pool_destroy(pool);
        close(file);
        return buffer;
    }

    wl_display *display;
    wl_registry *registry;
    std::map<std::string, std::pair<uint32_t, uint32_t>> globals;
    wl_compositor *compositor;
    wl_shm *shm;
    xdg_wm_base *base;
    zwlr_layer_shell_v1 *layers;
    org_kde_plasma_shell *plasma;
};

struct Panel {
    Panel(Client &owner, uint32_t place, const char *scope, uint32_t anchor, uint32_t wide, uint32_t high, int32_t zone)
        : client(owner)
        , surface(wl_compositor_create_surface(owner.compositor))
        , layer(zwlr_layer_shell_v1_get_layer_surface(owner.layers, surface, nullptr, place, scope))
    {
        static const zwlr_layer_surface_v1_listener listener = {
            [](void *data, zwlr_layer_surface_v1 *shown, uint32_t serial, uint32_t w, uint32_t h) {
                auto *panel = static_cast<Panel *>(data);
                panel->width = w;
                panel->height = h;
                ++panel->configures;
                zwlr_layer_surface_v1_ack_configure(shown, serial);
            },
            [](void *data, zwlr_layer_surface_v1 *) {
                static_cast<Panel *>(data)->closed = true;
            },
        };
        zwlr_layer_surface_v1_add_listener(layer, &listener, this);
        zwlr_layer_surface_v1_set_anchor(layer, anchor);
        zwlr_layer_surface_v1_set_size(layer, wide, high);
        zwlr_layer_surface_v1_set_exclusive_zone(layer, zone);
        wl_surface_commit(surface);
        client.until([&] { return configures > 0; });
        wl_surface_attach(surface, client.picture(static_cast<int>(width), static_cast<int>(height)), 0, 0);
        wl_surface_commit(surface);
        client.sync();
    }
    ~Panel()
    {
        zwlr_layer_surface_v1_destroy(layer);
        wl_surface_destroy(surface);
    }

    Client &client;
    wl_surface *surface;
    zwlr_layer_surface_v1 *layer;
    uint32_t width = 0;
    uint32_t height = 0;
    int configures = 0;
    bool closed = false;
};

struct Window {
    Window(Client &owner, const char *title, int wide, int high, const std::function<void(org_kde_plasma_surface *)> &rules = {})
        : client(owner)
        , surface(wl_compositor_create_surface(owner.compositor))
        , shell(xdg_wm_base_get_xdg_surface(owner.base, surface))
        , toplevel(xdg_surface_get_toplevel(shell))
    {
        static const xdg_surface_listener shellListener = {
            [](void *data, xdg_surface *shown, uint32_t serial) {
                ++static_cast<Window *>(data)->configures;
                xdg_surface_ack_configure(shown, serial);
                wl_surface_commit(static_cast<Window *>(data)->surface);
            },
        };
        static const xdg_toplevel_listener listener = {
            [](void *data, xdg_toplevel *, int32_t w, int32_t h, wl_array *states) {
                auto *window = static_cast<Window *>(data);
                window->width = w;
                window->height = h;
                window->active = false;
                const auto *state = static_cast<const uint32_t *>(states->data);
                for (size_t i = 0; i < states->size / sizeof(uint32_t); ++i) {
                    window->active = window->active || state[i] == XDG_TOPLEVEL_STATE_ACTIVATED;
                }
            },
            [](void *data, xdg_toplevel *) {
                static_cast<Window *>(data)->closed = true;
            },
            [](void *data, xdg_toplevel *, int32_t w, int32_t h) {
                static_cast<Window *>(data)->roomWidth = w;
                static_cast<Window *>(data)->roomHeight = h;
            },
            [](void *, xdg_toplevel *, wl_array *) {
            },
        };
        xdg_surface_add_listener(shell, &shellListener, this);
        xdg_toplevel_add_listener(toplevel, &listener, this);
        xdg_toplevel_set_title(toplevel, title);
        xdg_toplevel_set_app_id(toplevel, "org.kernora.test");
        if (rules) {
            manner = org_kde_plasma_shell_get_surface(client.plasma, surface);
            rules(manner);
        }
        wl_surface_commit(surface);
        client.until([&] { return configures > 0; });
        if (wide && high) {
            paint(wide, high);
        }
    }
    void paint(int wide, int high)
    {
        wl_surface_attach(surface, client.picture(wide, high), 0, 0);
        wl_surface_commit(surface);
        client.sync();
    }
    ~Window()
    {
        xdg_toplevel_destroy(toplevel);
        xdg_surface_destroy(shell);
        wl_surface_destroy(surface);
    }

    Client &client;
    wl_surface *surface;
    xdg_surface *shell;
    xdg_toplevel *toplevel;
    org_kde_plasma_surface *manner = nullptr;
    int configures = 0;
    int32_t width = 0;
    int32_t height = 0;
    int32_t roomWidth = 0;
    int32_t roomHeight = 0;
    bool active = false;
    bool closed = false;
};

struct List {
    explicit List(Client &owner)
        : client(owner)
        , manager(owner.bind<org_kde_plasma_window_management>(org_kde_plasma_window_management_interface))
    {
        CHECK(manager);
        static const org_kde_plasma_window_management_listener listener = {
            .show_desktop_changed = [](void *data, org_kde_plasma_window_management *, uint32_t state) { static_cast<List *>(data)->desktop = state != 0; },
            .window = [](void *, org_kde_plasma_window_management *, uint32_t) { CHECK(false); },
            .stacking_order_changed = [](void *, org_kde_plasma_window_management *, wl_array *) {},
            .stacking_order_uuid_changed = [](void *, org_kde_plasma_window_management *, const char *) {},
            .window_with_uuid = [](void *data, org_kde_plasma_window_management *, uint32_t, const char *uuid) { static_cast<List *>(data)->add(uuid); },
            .stacking_order_changed_2 = [](void *data, org_kde_plasma_window_management *) { static_cast<List *>(data)->askOrder(); },
        };
        org_kde_plasma_window_management_add_listener(manager, &listener, this);
        client.sync();
        client.sync();
    }
    void add(const std::string &uuid)
    {
        rows.push_back(std::make_unique<Row>());
        Row &row = *rows.back();
        row.uuid = uuid;
        row.proxy = org_kde_plasma_window_management_get_window_by_uuid(manager, uuid.c_str());
        static const org_kde_plasma_window_listener listener = {
            .title_changed = [](void *data, org_kde_plasma_window *, const char *text) { static_cast<Row *>(data)->title = text; },
            .app_id_changed = [](void *data, org_kde_plasma_window *, const char *text) { static_cast<Row *>(data)->app = text; },
            .state_changed = [](void *data, org_kde_plasma_window *, uint32_t flags) { static_cast<Row *>(data)->state = flags; },
            .virtual_desktop_changed = [](void *, org_kde_plasma_window *, int32_t) {},
            .themed_icon_name_changed = [](void *data, org_kde_plasma_window *, const char *text) { static_cast<Row *>(data)->icon = text; },
            .unmapped = [](void *data, org_kde_plasma_window *) { static_cast<Row *>(data)->gone = true; },
            .initial_state = [](void *data, org_kde_plasma_window *) { static_cast<Row *>(data)->ready = true; },
            .parent_window = [](void *, org_kde_plasma_window *, org_kde_plasma_window *) {},
            .geometry =
                [](void *data, org_kde_plasma_window *, int32_t x, int32_t y, uint32_t width, uint32_t height) {
                    auto *moved = static_cast<Row *>(data);
                    moved->x = x;
                    moved->y = y;
                    moved->width = width;
                    moved->height = height;
                },
            .icon_changed = [](void *, org_kde_plasma_window *) {},
            .pid_changed = [](void *data, org_kde_plasma_window *, uint32_t process) { static_cast<Row *>(data)->process = process; },
            .virtual_desktop_entered = [](void *data, org_kde_plasma_window *, const char *space) { static_cast<Row *>(data)->space = space; },
            .virtual_desktop_left = [](void *, org_kde_plasma_window *, const char *) {},
            .application_menu = [](void *, org_kde_plasma_window *, const char *, const char *) {},
            .activity_entered = [](void *, org_kde_plasma_window *, const char *) {},
            .activity_left = [](void *, org_kde_plasma_window *, const char *) {},
            .resource_name_changed = [](void *, org_kde_plasma_window *, const char *) {},
            .client_geometry = [](void *, org_kde_plasma_window *, int32_t, int32_t, uint32_t, uint32_t) {},
        };
        org_kde_plasma_window_add_listener(row.proxy, &listener, &row);
    }
    void askOrder()
    {
        fresh.clear();
        org_kde_plasma_stacking_order *asked = org_kde_plasma_window_management_get_stacking_order(manager);
        static const org_kde_plasma_stacking_order_listener listener = {
            .window = [](void *data, org_kde_plasma_stacking_order *, const char *uuid) { static_cast<List *>(data)->fresh.emplace_back(uuid); },
            .done =
                [](void *data, org_kde_plasma_stacking_order *finished) {
                    auto *list = static_cast<List *>(data);
                    list->order = std::exchange(list->fresh, {});
                    org_kde_plasma_stacking_order_destroy(finished);
                },
        };
        org_kde_plasma_stacking_order_add_listener(asked, &listener, this);
    }
    Row *named(const std::string &title)
    {
        for (const auto &row : rows) {
            if (row->title == title && row->ready && !row->gone) {
                return row.get();
            }
        }
        return nullptr;
    }

    Client &client;
    org_kde_plasma_window_management *manager;
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<std::string> fresh;
    std::vector<std::string> order;
    bool desktop = false;
};

constexpr uint32_t left = ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;
constexpr uint32_t right = ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
constexpr uint32_t top = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP;
constexpr uint32_t bottom = ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;

void desktopClient(const char *result)
{
    Client client;
    CHECK(client.layers && client.plasma);
    Panel wall(client, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "desktop", left | right | top | bottom, 0, 0, -1);
    CHECK(wall.width == 400 && wall.height == 300);
    auto bar = std::make_unique<Panel>(client, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "dock", left | right | bottom, 0, 40, 40);
    CHECK(bar->width == 400 && bar->height == 40);

    Window first(client, "First", 200, 100);
    CHECK(first.roomWidth == 400 && first.roomHeight == 260);
    List list(client);
    client.until([&] { return list.named("First") && list.named("First")->width == 200; });
    CHECK(list.rows.size() == 1);
    Row &one = *list.named("First");
    CHECK(one.app == "org.kernora.test" && one.icon == "test-picture" && one.process == static_cast<uint32_t>(getpid()));
    CHECK(!one.space.empty());
    struct Desktops {
        std::vector<std::string> ids;
        uint32_t rows = 0;
        std::string name;
        bool active = false;
        bool ready = false;
    } desktops;
    auto *spaces = client.bind<org_kde_plasma_virtual_desktop_management>(org_kde_plasma_virtual_desktop_management_interface);
    CHECK(spaces);
    static const org_kde_plasma_virtual_desktop_management_listener spacesListener = {
        .desktop_created = [](void *data, org_kde_plasma_virtual_desktop_management *, const char *id, uint32_t position) {
            auto &ids = static_cast<Desktops *>(data)->ids;
            CHECK(position == ids.size());
            ids.emplace_back(id);
        },
        .desktop_removed = [](void *, org_kde_plasma_virtual_desktop_management *, const char *) { CHECK(false); },
        .done = [](void *, org_kde_plasma_virtual_desktop_management *) {},
        .rows = [](void *data, org_kde_plasma_virtual_desktop_management *, uint32_t rows) { static_cast<Desktops *>(data)->rows = rows; },
    };
    org_kde_plasma_virtual_desktop_management_add_listener(spaces, &spacesListener, &desktops);
    client.sync();
    CHECK(desktops.ids == std::vector{one.space});
    CHECK(desktops.rows == 2);
    auto *space = org_kde_plasma_virtual_desktop_management_get_virtual_desktop(spaces, one.space.c_str());
    static const org_kde_plasma_virtual_desktop_listener spaceListener = {
        .desktop_id = [](void *data, org_kde_plasma_virtual_desktop *, const char *id) { CHECK(static_cast<Desktops *>(data)->ids.front() == id); },
        .name = [](void *data, org_kde_plasma_virtual_desktop *, const char *name) { static_cast<Desktops *>(data)->name = name; },
        .activated = [](void *data, org_kde_plasma_virtual_desktop *) { static_cast<Desktops *>(data)->active = true; },
        .deactivated = [](void *data, org_kde_plasma_virtual_desktop *) { static_cast<Desktops *>(data)->active = false; },
        .done = [](void *data, org_kde_plasma_virtual_desktop *) { static_cast<Desktops *>(data)->ready = true; },
        .removed = [](void *, org_kde_plasma_virtual_desktop *) { CHECK(false); },
    };
    org_kde_plasma_virtual_desktop_add_listener(space, &spaceListener, &desktops);
    client.until([&] { return desktops.ready; });
    CHECK(desktops.active && desktops.name == "Desktop 1");
    org_kde_plasma_virtual_desktop_destroy(space);
    org_kde_plasma_virtual_desktop_management_destroy(spaces);
    CHECK(one.x == 100 && one.y == 80 && one.width == 200 && one.height == 100);
    CHECK(one.state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE);
    CHECK(!(one.state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPTASKBAR));

    Window second(client, "Second", 100, 100);
    client.until([&] { return list.named("Second") && second.active; });
    Row &two = *list.named("Second");
    client.until([&] { return !(one.state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE); });
    client.until([&] { return list.order == std::vector{one.uuid, two.uuid}; });

    {
        Window slow(client, "Slow", 0, 0);
        client.until([&] { return list.named("Slow"); });
        const Row &early = *list.named("Slow");
        CHECK(early.app == "org.kernora.test" && early.width == 0);
        CHECK(!(early.state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE));
        client.sync();
        CHECK(second.active && std::ranges::find(list.order, early.uuid) == list.order.end());
        slow.paint(80, 60);
        client.until([&] { return early.state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE && early.width == 80; });
        client.until([&] { return !list.order.empty() && list.order.back() == early.uuid; });
    }
    client.until([&] { return second.active; });

    Window tip(client, "Tip", 60, 20, [](org_kde_plasma_surface *rules) {
        org_kde_plasma_surface_set_role(rules, ORG_KDE_PLASMA_SURFACE_ROLE_TOOLTIP);
        org_kde_plasma_surface_set_position(rules, 11, 22);
        org_kde_plasma_surface_set_skip_taskbar(rules, 1);
    });
    client.until([&] { return list.named("Tip") && list.named("Tip")->width == 60; });
    CHECK(list.named("Tip")->x == 11 && list.named("Tip")->y == 22);
    CHECK(list.named("Tip")->state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPTASKBAR);
    CHECK(second.active && !tip.active);

    constexpr uint32_t active = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE;
    constexpr uint32_t minimised = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED;
    org_kde_plasma_window_set_state(one.proxy, active, active);
    client.until([&] { return one.state & active && first.active && !second.active; });
    org_kde_plasma_window_set_state(one.proxy, minimised, minimised);
    client.until([&] { return one.state & minimised && second.active; });
    org_kde_plasma_window_set_state(one.proxy, active, active);
    client.until([&] { return !(one.state & minimised) && first.active; });

    constexpr uint32_t maximised = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED;
    org_kde_plasma_window_set_state(one.proxy, maximised, maximised);
    client.until([&] { return first.width == 400 && first.height == 260; });
    bar.reset();
    client.until([&] { return first.height == 300; });

    org_kde_plasma_window_management_show_desktop(list.manager, 1);
    client.until([&] { return list.desktop && !first.active; });
    org_kde_plasma_window_management_show_desktop(list.manager, 0);
    client.until([&] { return !list.desktop && first.active; });

    org_kde_plasma_window_close(two.proxy);
    client.until([&] { return second.closed; });
    {
        const Window brief(client, "Brief", 50, 50);
        client.until([&] { return list.named("Brief"); });
    }
    client.until([&] { return list.rows.back()->gone; });
    CHECK(bool(std::ofstream(result)));
}

void strangerClient(const char *result)
{
    const Client client;
    CHECK(client.layers);
    CHECK(!client.globals.contains("org_kde_plasma_window_management"));
    CHECK(bool(std::ofstream(result)));
}

void launch(const char *self, const char *engine, const char *bridge, const std::string &mode, bool trusted)
{
    const Folder folder;
    const fs::path applications = folder.path / "share/applications";
    const fs::path result = folder.path / "result";
    fs::create_directories(applications);
    std::ofstream(applications / "org.kernora.test.desktop")
        << "[Desktop Entry]\nName=Test\nIcon=test-picture\nExec=\"" << self << "\" %U\n"
        << (trusted ? "X-KDE-Wayland-Interfaces=org_kde_kwin_keystate,org_kde_plasma_window_management\n" : "") << "\n[Desktop Action x]\nIcon=other\n";
    const pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        setenv("XDG_RUNTIME_DIR", folder.path.c_str(), 1);
        setenv("XDG_DATA_DIRS", (folder.path / "share").c_str(), 1);
        execl(engine, engine, "--headless", "400x300", "--", bridge, "--", self, mode.c_str(), result.c_str(), static_cast<const char *>(nullptr));
        _exit(127);
    }
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(fs::exists(result));
}

void programs()
{
    const Folder folder;
    const fs::path strong = folder.path / "strong";
    const fs::path weak = folder.path / "weak";
    fs::create_directories(strong);
    fs::create_directories(weak);
    std::ofstream(strong / "a.desktop") << "[Desktop Entry]\nIcon=strong\nExec=sh -c x\n";
    std::ofstream(weak / "a.desktop") << "[Desktop Entry]\nIcon=weak\nX-KDE-Wayland-Interfaces=one\nExec=sh\n";
    std::ofstream(weak / "b.desktop") << "[Other]\nIcon=no\n[Desktop Entry]\nIcon=b\nExec=/bin/sh\nX-KDE-Wayland-Interfaces=two,three\n";
    bridge::Programs known({strong, weak, folder.path / "missing"});
    const fs::path shell = fs::canonical("/bin/sh");
    CHECK(known.iconOf("a") == "strong" && known.iconOf("A") == "strong" && known.iconOf("b") == "b" && known.iconOf("c").empty());
    CHECK(!known.mayUse(shell, "one") && known.mayUse(shell, "two") && known.mayUse(shell, "three") && !known.mayUse(shell, "two,three"));
    CHECK(!known.mayUse("/bin/other", "two") && !known.mayUse("", "two"));
    std::ofstream(weak / "quiet.desktop") << "[Desktop Entry]\nStartupNotify=false\n[Desktop Action x]\nStartupNotify=true\n";
    std::ofstream(weak / "loud.desktop") << "[Desktop Entry]\nX-KDE-StartupNotify=true\nStartupNotify=false\n";
    fs::create_directories(folder.path / "own/applications");
    std::ofstream(folder.path / "own/applications/b.desktop") << "[Desktop Entry]\nStartupNotify=false\n";
    unsetenv("XDG_DATA_HOME");
    CHECK(known.announcesLaunch("a") && known.announcesLaunch("b") && known.announcesLaunch("loud") && !known.announcesLaunch("quiet"));
    CHECK(!known.announcesLaunch("c") && !known.announcesLaunch("") && !known.announcesLaunch("../weak/a"));
    setenv("XDG_DATA_HOME", (folder.path / "own").c_str(), 1);
    CHECK(known.announcesLaunch("a") && !known.announcesLaunch("b"));
    fs::remove(weak / "b.desktop");
    fs::last_write_time(weak, fs::file_time_type::clock::now() + 5s);
    CHECK(!known.mayUse(shell, "two") && known.iconOf("b").empty());
    CHECK(bridge::Programs::running(getpid()) == fs::read_symlink("/proc/self/exe"));
    CHECK(!bridge::Programs::running(0) && !bridge::Programs::running(-1));
}
}

int main(int count, char **words)
{
    CHECK(count >= 2);
    const std::string mode = words[1];
    const std::string self = fs::read_symlink("/proc/self/exe").string();
    if (mode == "programs") {
        programs();
    } else if (mode == "desktop-client") {
        desktopClient(words[2]);
    } else if (mode == "stranger-client") {
        strangerClient(words[2]);
    } else {
        CHECK(count == 4);
        launch(self.c_str(), words[2], words[3], mode + "-client", mode == "desktop");
    }
}
