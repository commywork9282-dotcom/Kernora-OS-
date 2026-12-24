// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "pictures.h"
#include "session_lock.h"
#include "sync.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"
#include "text.h"
#include "x11/server.h"
#include "../lock/ipc.h"

#include <alpha-modifier-v1-client.h>
#include <blur-client.h>
#include <contrast-client.h>
#include <content-type-v1-client.h>
#include <cursor-shape-v1-client.h>
#include <fractional-scale-v1-client.h>
#include <kde-output-device-v2-client.h>
#include <kde-output-management-v2-client.h>
#include <kde-output-order-v1-client.h>
#include <kde-screen-edge-v1-client.h>
#include <keystate-client.h>
#include <plasma-window-management-client.h>
#include <keyboard-shortcuts-inhibit-unstable-v1-client.h>
#include <linux-dmabuf-v1-client.h>
#include <ext-data-control-v1-client.h>
#include <wlr-data-control-unstable-v1-client.h>
#include <wlr-layer-shell-unstable-v1-client.h>
#include <primary-selection-unstable-v1-client.h>
#include <pointer-constraints-unstable-v1-client.h>
#include <pointer-gestures-unstable-v1-client.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#include <presentation-time-client.h>
#pragma GCC diagnostic pop
#include <relative-pointer-unstable-v1-client.h>
#include <security-context-v1-client.h>
#include <server-decoration-palette-client.h>
#include <shadow-client.h>
#include <tablet-v2-client.h>
#include <tearing-control-v1-client.h>
#include <text-input-unstable-v1-client.h>
#include <text-input-unstable-v2-client.h>
#include <text-input-unstable-v3-client.h>
#include <viewporter-client.h>
#include <xdg-decoration-unstable-v1-client.h>
#include <xdg-activation-v1-client.h>
#include <xdg-system-bell-v1-client.h>
#include <idle-client.h>
#include <linux-drm-syncobj-v1-client.h>
#include <xdg-dialog-v1-client.h>
#include <xdg-foreign-unstable-v2-client.h>
#include <xdg-output-unstable-v1-client.h>
#include <xdg-shell-client.h>
#include <xdg-toplevel-drag-v1-client.h>
#include <xdg-toplevel-icon-v1-client.h>
#include <zkde-screencast-unstable-v1-client.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <poll.h>
#include <random>
#include <set>
#include <signal.h>
#include <source_location>
#include <string>
#include <string_view>
#include <sys/prctl.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <map>
#include <xcb/xcb.h>

namespace
{
using namespace std::chrono_literals;
using kengine::Nanoseconds;
using Pixel = std::array<uint8_t, 4>;
constexpr Pixel black{0, 0, 0, 255};
constexpr Pixel red{255, 0, 0, 255};
constexpr Pixel green{0, 255, 0, 255};
constexpr Pixel blue{0, 0, 255, 255};
constexpr uint32_t redWord = 0xffff0000;
constexpr uint32_t greenWord = 0xff00ff00;
constexpr uint32_t blueWord = 0xff0000ff;
constexpr Nanoseconds interval = 16666667;
constexpr int width = 144;
constexpr int height = 120;

void check(bool ok, std::string_view what, const std::source_location &location)
{
    if (!ok) {
        std::fprintf(stderr, "%s:%u: %.*s\n", location.file_name(), location.line(), static_cast<int>(what.size()), what.data());
        std::exit(1);
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, std::source_location::current())

struct Directory {
    Directory()
    {
        std::string pattern = "/tmp/kdp-bridge-XXXXXX";
        char *made = mkdtemp(pattern.data());
        CHECK(made);
        path = made;
    }
    ~Directory()
    {
        std::filesystem::remove_all(path);
    }
    std::string path;
};

struct DmaFeedback final : kengine::DmaBufImporter {
    dev_t device() const override { return makedev(226, 128); }
    std::span<const kengine::DmaFormat> formats() const override { return supported; }
    std::unique_ptr<kengine::DmaTexture> import(const kengine::DmaBuffer &) const override
    {
        CHECK(false);
        return nullptr;
    }
    static constexpr uint32_t xrgb = 0x34325258;
    const std::array<kengine::DmaFormat, 1> supported{{{xrgb, 0, 0}}};
};

#include "pretend.inc"
#include "timelines.inc"

struct World {
    explicit World(bool dmaFeedback = false, std::string cursorTheme = "default", std::string lockProgram = {}, std::optional<float> fixedScale = 1.0f, uint32_t roles = 0, bool pretendsGpu = false, bridge::Forbearance forbearance = {}, bool desk = false)
        : engine(loop, screen, checked({directory.path, {"evdev", "pc105", "us", "", ""}, fixedScale, {0, 0, 0, 1}, [this] { return now; }, std::move(cursorTheme)}))
    {
        CHECK(setenv("XDG_RUNTIME_DIR", directory.path.c_str(), 1) == 0);
        CHECK(setenv("WAYLAND_DISPLAY", "wayland-test", 1) == 0);
        if (dmaFeedback) {
            engine.server().offerDmabufs(dma);
        }
        CHECK(engine.start());
        CHECK(quit);
        int pair[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) == 0);
        CHECK(engine.server().adopt(kdp::UniqueFd(pair[0]), (lockProgram.empty() ? 3 : 11) | roles));
        kdp::UniqueFd bridgeSocket(pair[1]);
        if (pretendsGpu) {
            int outer[2];
            CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, outer) == 0);
            pretender.emplace(kdp::UniqueFd(outer[0]), std::move(bridgeSocket));
            bridgeSocket = kdp::UniqueFd(outer[1]);
        }
        worker = std::thread([this, socket = std::move(bridgeSocket), lockProgram = std::move(lockProgram), forbearance = std::move(forbearance), desk]() mutable {
            auto display = kdp::Display::use(std::move(socket), "bridge-test");
            CHECK(display);
            auto *engineDisplay = display.get();
            bridge::Bridge bridge(std::move(display));
            bridge.forbearance = std::move(forbearance);
            if (desk) {
                bridge.trust(getpid());
            }
            CHECK(bridge.start("wayland-test"));
            if (tracks) {
                bridge::Sync::announce(bridge.wayland(), std::make_unique<TestTimelines>(*tracks));
            }
            if (!lockProgram.empty()) {
                CHECK(bridge::startSessionLock(bridge, *engineDisplay, lockProgram));
            }
            xDisplay = bridge.xwayland().display().name();
            xAuthority = bridge.xwayland().display().authority();
            auto *stop = wl_event_loop_add_fd(bridge.loop(), quit.get(), WL_EVENT_READABLE,
                [](int, uint32_t, void *data) {
                    static_cast<bridge::Bridge *>(data)->stop(0);
                    return 0;
                }, &bridge);
            CHECK(stop);
            workerTid = gettid();
            ready = true;
            CHECK(bridge.run() == 0);
            wl_event_source_remove(stop);
        });
        until([&] { return ready.load(); });
        aim(4, 4);
    }
    ~World()
    {
        CHECK(eventfd_write(quit.get(), 1) == 0);
        worker.join();
        CHECK(engine.oldPixels() == 0);
    }
    static kengine::Engine::Options checked(kengine::Engine::Options options)
    {
        options.drawing = kengine::Engine::Drawing::Checked;
        return options;
    }
    void turn(bool present = true)
    {
        loop.turn(0);
        if (present && screen.waiting()) {
            now += interval;
            screen.show(now);
            loop.turn(0);
        }
    }
    void until(const std::function<bool()> &condition, bool present = true,
               std::chrono::milliseconds timeout = 1000ms,
               const std::source_location &location = std::source_location::current())
    {
        const auto end = std::chrono::steady_clock::now() + timeout;
        while (!condition()) {
            check(std::chrono::steady_clock::now() < end, "condition timed out", location);
            turn(present);
            std::this_thread::sleep_for(1ms);
        }
    }
    void aim(float x, float y)
    {
        screen.input().pointerPlaced(now, x / width, y / height);
    }
    void click(float x, float y)
    {
        aim(x, y);
        screen.input().pointerButton(now, BTN_LEFT, true);
        screen.input().pointerButton(now, BTN_LEFT, false);
    }
    kengine::Rect focused()
    {
        const auto area = engine.desktop().place(engine.desktop().focused());
        CHECK(area);
        return *area;
    }
    void clean(size_t clients = 1)
    {
        until([&] { return engine.server().clients() == clients; });
        if (clients == 1) {
            CHECK(engine.desktop().focused() == 0);
            const auto frame = engine.desktop().scene().frame({{0, 0, width, height}, 1}, now);
            CHECK(std::ranges::none_of(frame.items, [](const kengine::Item &item) { return item.buffer && (item.layer >> 32) != 0; }));
            for (kengine::LayerId client = 2; client <= connections; ++client) {
                for (kengine::LayerId layer = 2; layer != 128; ++layer) {
                    CHECK(!engine.desktop().scene().exists((client << 32) | layer));
                }
            }
        }
    }

    Directory directory;
    Nanoseconds now = 5000000000;
    kengine::Loop loop;
    kengine::Headless screen{{width, height, 60000}, kengine::Headless::Clock::Stepped};
    DmaFeedback dma;
    kengine::Engine engine;
    kdp::UniqueFd quit{eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)};
    std::atomic<bool> ready{false};
    std::string xDisplay;
    std::string xAuthority;
    pid_t workerTid = -1;
    std::optional<GpuPretender> pretender;
    std::thread worker;
    size_t connections = 1;
};

struct Client {
    explicit Client(World *testWorld = nullptr, const std::string &socket = "wayland-test")
        : world(testWorld)
        , display(wl_display_connect(testWorld ? socket.c_str() : nullptr))
    {
        CHECK(display);
        if (world) {
            ++world->connections;
        }
        auto *registry = keep(wl_display_get_registry(display));
        static const wl_registry_listener listener{
            [](void *data, wl_registry *reg, uint32_t name, const char *interface, uint32_t version) {
                auto &self = *static_cast<Client *>(data);
                self.bind(reg, name, interface, version, wl_compositor_interface, self.compositor);
                self.bind(reg, name, interface, version, zwp_keyboard_shortcuts_inhibit_manager_v1_interface, self.inhibition);
                self.bind(reg, name, interface, version, wl_subcompositor_interface, self.subcompositor);
                self.bind(reg, name, interface, version, wl_shm_interface, self.shm);
                self.bind(reg, name, interface, version, wl_seat_interface, self.seat);
                self.bind(reg, name, interface, version, zwp_pointer_constraints_v1_interface, self.constraints);
                self.bind(reg, name, interface, version, zwp_relative_pointer_manager_v1_interface, self.relative);
                self.bind(reg, name, interface, version, zwp_pointer_gestures_v1_interface, self.pointerGestures);
                self.bind(reg, name, interface, version, zwp_tablet_manager_v2_interface, self.tabletManager);
                self.bind(reg, name, interface, version, wl_data_device_manager_interface, self.dataManager);
                self.bind(reg, name, interface, version, xdg_wm_base_interface, self.shell);
                self.bind(reg, name, interface, version, xdg_activation_v1_interface, self.activation);
                self.bind(reg, name, interface, version, xdg_system_bell_v1_interface, self.bell);
                self.bind(reg, name, interface, version, org_kde_kwin_idle_interface, self.idle);
                self.bind(reg, name, interface, version, xdg_toplevel_drag_manager_v1_interface, self.toplevelDrag);
                self.bind(reg, name, interface, version, wp_viewporter_interface, self.viewporter);
                self.bind(reg, name, interface, version, wp_alpha_modifier_v1_interface, self.alphaModifier);
                self.bind(reg, name, interface, version, wp_fractional_scale_manager_v1_interface, self.fractional);
                self.bind(reg, name, interface, version, zwp_primary_selection_device_manager_v1_interface, self.primary);
                self.bind(reg, name, interface, version, zxdg_decoration_manager_v1_interface, self.decorations);
                self.bind(reg, name, interface, version, zwp_linux_dmabuf_v1_interface, self.dmabuf);
                self.bind(reg, name, interface, version, zwlr_layer_shell_v1_interface, self.layers);
                self.bind(reg, name, interface, version, kde_screen_edge_manager_v1_interface, self.screenEdges);
            },
            [](void *, wl_registry *, uint32_t) {},
        };
        wl_registry_add_listener(registry, &listener, this);
        sync();
        CHECK(compositor && subcompositor && shm && shell && viewporter && fractional && seat && dataManager && primary && decorations);
        static const xdg_wm_base_listener shellListener{
            [](void *data, xdg_wm_base *base, uint32_t serial) {
                auto &self = *static_cast<Client *>(data);
                self.pings.push_back(serial);
                if (self.answers) {
                    xdg_wm_base_pong(base, serial);
                }
            },
        };
        xdg_wm_base_add_listener(shell, &shellListener, this);
    }
    ~Client()
    {
        for (auto *proxy : proxies) {
            wl_proxy_destroy(proxy);
        }
        wl_display_disconnect(display);
    }
    template<class T>
    T *keep(T *object)
    {
        CHECK(object);
        proxies.push_back(reinterpret_cast<wl_proxy *>(object));
        return object;
    }
    template<class T>
    void forget(T *object)
    {
        CHECK(std::erase(proxies, reinterpret_cast<wl_proxy *>(object)) == 1);
    }
    template<class T>
    void bind(wl_registry *registry, uint32_t name, std::string_view type, uint32_t version, const wl_interface &interface, T *&object)
    {
        if (type == interface.name) {
            object = keep(static_cast<T *>(wl_registry_bind(registry, name, &interface, std::min(version, static_cast<uint32_t>(interface.version)))));
        }
    }
    wl_surface *surface()
    {
        return keep(wl_compositor_create_surface(compositor));
    }
    int dispatch()
    {
        if (wl_display_dispatch_pending(display) < 0) {
            return -1;
        }
        if (wl_display_flush(display) < 0 && errno != EAGAIN) {
            return -1;
        }
        pollfd fd{wl_display_get_fd(display), POLLIN, 0};
        const int available = poll(&fd, 1, world ? 0 : 10);
        CHECK(available >= 0);
        return available > 0 ? wl_display_dispatch(display) : 0;
    }
    void wait(const std::function<bool()> &condition, bool present = true,
              const std::source_location &location = std::source_location::current())
    {
        const auto dispatchUntil = [&] {
            const int result = dispatch();
            check(result >= 0, "Wayland disconnected", location);
            return condition();
        };
        if (world) {
            world->until(dispatchUntil, present, 1500ms, location);
            return;
        }
        const auto end = std::chrono::steady_clock::now() + 1500ms;
        while (!dispatchUntil()) {
            check(std::chrono::steady_clock::now() < end, "Wayland event timed out", location);
        }
    }
    void sync(bool present = true)
    {
        bool done = false;
        auto *callback = wl_display_sync(display);
        const wl_callback_listener listener{
            [](void *data, wl_callback *, uint32_t) { *static_cast<bool *>(data) = true; },
        };
        wl_callback_add_listener(callback, &listener, &done);
        wait([&] { return done; }, present);
        wl_callback_destroy(callback);
    }
    void answered()
    {
        auto *request = xdg_activation_v1_get_activation_token(activation);
        bool done = false;
        static const xdg_activation_token_v1_listener listener{
            [](void *data, xdg_activation_token_v1 *, const char *) { *static_cast<bool *>(data) = true; },
        };
        xdg_activation_token_v1_add_listener(request, &listener, &done);
        xdg_activation_token_v1_commit(request);
        wait([&] { return done; });
        xdg_activation_token_v1_destroy(request);
    }

    World *world;
    wl_display *display;
    std::vector<uint32_t> pings;
    bool answers = true;
    std::vector<wl_proxy *> proxies;
    zwp_keyboard_shortcuts_inhibit_manager_v1 *inhibition = nullptr;
    zwp_pointer_gestures_v1 *pointerGestures = nullptr;
    zwp_tablet_manager_v2 *tabletManager = nullptr;
    wl_compositor *compositor = nullptr;
    zwp_pointer_constraints_v1 *constraints = nullptr;
    zwp_relative_pointer_manager_v1 *relative = nullptr;
    wl_subcompositor *subcompositor = nullptr;
    wl_shm *shm = nullptr;
    wl_seat *seat = nullptr;
    wl_data_device_manager *dataManager = nullptr;
    xdg_wm_base *shell = nullptr;
    xdg_activation_v1 *activation = nullptr;
    xdg_system_bell_v1 *bell = nullptr;
    org_kde_kwin_idle *idle = nullptr;
    xdg_toplevel_drag_manager_v1 *toplevelDrag = nullptr;
    wp_viewporter *viewporter = nullptr;
    wp_alpha_modifier_v1 *alphaModifier = nullptr;
    wp_fractional_scale_manager_v1 *fractional = nullptr;
    zwp_primary_selection_device_manager_v1 *primary = nullptr;
    zxdg_decoration_manager_v1 *decorations = nullptr;
    zwp_linux_dmabuf_v1 *dmabuf = nullptr;
    zwlr_layer_shell_v1 *layers = nullptr;
    kde_screen_edge_manager_v1 *screenEdges = nullptr;
};

struct Window {
    explicit Window(Client &client, bool top = true)
        : surface(client.surface())
        , shell(client.keep(xdg_wm_base_get_xdg_surface(client.shell, surface)))
        , toplevel(top ? client.keep(xdg_surface_get_toplevel(shell)) : nullptr)
    {
        static const xdg_surface_listener shellListener{
            [](void *data, xdg_surface *shellSurface, uint32_t configureSerial) {
                auto &self = *static_cast<Window *>(data);
                self.serial = configureSerial;
                ++self.configures;
                if (self.acknowledge) {
                    xdg_surface_ack_configure(shellSurface, configureSerial);
                }
            },
        };
        xdg_surface_add_listener(shell, &shellListener, this);
        if (toplevel) {
            static const xdg_toplevel_listener listener{
                [](void *data, xdg_toplevel *, int32_t requestedWidth, int32_t requestedHeight, wl_array *flags) {
                    auto &self = *static_cast<Window *>(data);
                    self.w = requestedWidth;
                    self.h = requestedHeight;
                    const auto *words = static_cast<const uint32_t *>(flags->data);
                    self.states.clear();
                    if (flags->size) {
                        self.states.assign(words, words + flags->size / sizeof(uint32_t));
                    }
                },
                [](void *, xdg_toplevel *) {},
                [](void *, xdg_toplevel *, int32_t, int32_t) {},
                [](void *, xdg_toplevel *, wl_array *) {},
            };
            xdg_toplevel_add_listener(toplevel, &listener, this);
        }
    }
    bool state(uint32_t value) const
    {
        return std::ranges::find(states, value) != states.end();
    }
    void configure(Client &client)
    {
        const int previous = configures;
        wl_surface_commit(surface);
        client.wait([&] { return configures > previous; });
        CHECK(serial != 0);
    }

    wl_surface *surface;
    xdg_surface *shell;
    xdg_toplevel *toplevel;
    bool acknowledge = true;
    uint32_t serial = 0;
    int configures = 0;
    int32_t w = 0;
    int32_t h = 0;
    std::vector<uint32_t> states;
};

struct Buffer {
    Buffer(Client &client, int columns, int rows, uint32_t color, bool sealed = true, int extra = 0)
        : w(columns)
        , h(rows)
        , bytes(columns * rows * 4)
    {
        if (sealed) {
            file = kdp::UniqueFd(memfd_create("wayland-test", MFD_CLOEXEC | MFD_ALLOW_SEALING));
        } else {
            char path[] = "/tmp/kdp-bridge-shm-XXXXXX";
            file = kdp::UniqueFd(mkstemp(path));
            CHECK(unlink(path) == 0);
        }
        CHECK(file);
        CHECK(ftruncate(file.get(), bytes + extra) == 0);
        if (sealed) {
            CHECK(fcntl(file.get(), F_ADD_SEALS, F_SEAL_SHRINK) == 0);
        }
        for (int y = 0; y < h; ++y) {
            row(y, color);
        }
        auto *pool = wl_shm_create_pool(client.shm, file.get(), bytes + extra);
        proxy = client.keep(wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_XRGB8888));
        wl_shm_pool_destroy(pool);
        static const wl_buffer_listener listener{
            [](void *data, wl_buffer *) { ++*static_cast<int *>(data); },
        };
        wl_buffer_add_listener(proxy, &listener, &releases);
    }
    void row(int y, uint32_t color)
    {
        const std::vector<uint32_t> pixels(static_cast<size_t>(w), color);
        CHECK(pwrite(file.get(), pixels.data(), w * 4, y * w * 4) == w * 4);
    }
    void attach(wl_surface *surface)
    {
        wl_surface_attach(surface, proxy, 0, 0);
        wl_surface_damage_buffer(surface, 0, 0, w, h);
    }
    void commit(wl_surface *surface)
    {
        attach(surface);
        wl_surface_commit(surface);
    }

    int w;
    int h;
    int bytes;
    kdp::UniqueFd file;
    wl_buffer *proxy;
    int releases = 0;
};

template<class T>
T *global(Client &client, const wl_interface &interface, const std::function<void(T *)> &bound = {}, uint32_t newest = UINT32_MAX)
{
    struct Find {
        Client &client;
        const wl_interface &interface;
        const std::function<void(T *)> &bound;
        uint32_t newest;
        T *object = nullptr;
    } search{client, interface, bound, newest};
    auto *registryProxy = wl_display_get_registry(client.display);
    const wl_registry_listener listener{
        [](void *data, wl_registry *registry, uint32_t name, const char *type, uint32_t version) {
            auto &find = *static_cast<Find *>(data);
            const T *before = find.object;
            find.client.bind(registry, name, type, std::min(version, find.newest), find.interface, find.object);
            if (find.object != before && find.bound) {
                find.bound(find.object);
            }
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registryProxy, &listener, &search);
    client.sync();
    wl_registry_destroy(registryProxy);
    CHECK(search.object);
    return search.object;
}

struct Frame {
    Frame(Client &client, wl_surface *surface)
        : callback(client.keep(wl_surface_frame(surface)))
    {
        static const wl_callback_listener listener{
            [](void *data, wl_callback *, uint32_t stamp) {
                auto &self = *static_cast<Frame *>(data);
                ++self.count;
                self.time = stamp;
            },
        };
        wl_callback_add_listener(callback, &listener, this);
    }
    void wait(Client &client)
    {
        client.wait([&] { return count == 1; });
        client.forget(callback);
        wl_callback_destroy(callback);
    }
    wl_callback *callback;
    int count = 0;
    uint32_t time = 0;
};

struct OnScreen {
    OnScreen(Client &owner, wl_surface *surface)
        : client(owner)
    {
        static const wp_presentation_feedback_listener listener{
            [](void *, struct wp_presentation_feedback *, wl_output *) {},
            [](void *data, struct wp_presentation_feedback *feedback, uint32_t, uint32_t seconds, uint32_t rest, uint32_t, uint32_t, uint32_t, uint32_t) {
                auto &self = *static_cast<OnScreen *>(data);
                ++self.count;
                self.milliseconds = static_cast<uint32_t>((uint64_t{seconds} * 1000000000 + rest) / 1000000);
                self.client.forget(feedback);
                wp_presentation_feedback_destroy(feedback);
            },
            [](void *, struct wp_presentation_feedback *) {},
        };
        struct wp_presentation_feedback *feedback = client.keep(wp_presentation_feedback(global<wp_presentation>(client, wp_presentation_interface), surface));
        wp_presentation_feedback_add_listener(feedback, &listener, this);
    }
    Client &client;
    int count = 0;
    uint32_t milliseconds = 0;
};

void pictureClient(const char *ready)
{
    CHECK(!getenv("KDP_SOCKET"));
    CHECK(bridge::cleaned("window\xff") == "window\xef\xbf\xbd");
    CHECK(bridge::cleaned("test\xc0") == "test\xef\xbf\xbd");
    CHECK(bridge::oneLine(" \n two\t\twords\xc2\xa0\xe2\x80\xa8here\xe3\x80\x80 ") == "two words here");
    CHECK(bridge::oneLine("\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82") == "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82" && bridge::oneLine(" \t").empty());
    CHECK(bridge::printable("a\x01" "b\xe2\x80\x8b" "c\xc2\xad \xf0\x9f\x98\x80\xee\x80\x80") == "abc \xf0\x9f\x98\x80");
    Client client;
    Window window(client);
    uint32_t scale = 0;
    auto *fraction = client.keep(wp_fractional_scale_manager_v1_get_fractional_scale(client.fractional, window.surface));
    const wp_fractional_scale_v1_listener listener{
        [](void *data, wp_fractional_scale_v1 *, uint32_t preferred) { *static_cast<uint32_t *>(data) = preferred; },
    };
    wp_fractional_scale_v1_add_listener(fraction, &listener, &scale);
    xdg_toplevel_set_title(window.toplevel, "window\xff");
    xdg_toplevel_set_app_id(window.toplevel, "test\xc0");
    client.sync();
    CHECK(window.configures == 0);
    window.configure(client);
    CHECK(scale == 180);
    Buffer buffer(client, 60, 48, blueWord);
    const std::vector<uint32_t> middle(40, redWord);
    for (int y = 8; y < 40; ++y) {
        CHECK(pwrite(buffer.file.get(), middle.data(), 160, (y * 60 + 10) * 4) == 160);
    }
    xdg_surface_set_window_geometry(window.shell, 10, 8, 40, 32);
    OnScreen seen(client, window.surface);
    buffer.commit(window.surface);
    client.wait([&] { return seen.count == 1; });
    CHECK(bool(std::ofstream(ready)));
    for (;;) {
        pause();
    }
}

void executable(const char *self, const char *engine, const char *bridge)
{
    Directory directory;
    const std::string picture = directory.path + "/picture.pam";
    const std::string ready = directory.path + "/presented";
    CHECK(bool(std::ofstream(directory.path + "/kwinrc") << "[Plugins]\nkwin4_effect_shapecornersEnabled=false\n[KDE]\nAnimationDurationFactor=0\n"));
    const pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        CHECK(setenv("XDG_RUNTIME_DIR", directory.path.c_str(), 1) == 0);
        CHECK(setenv("XDG_CONFIG_HOME", directory.path.c_str(), 1) == 0);
        execl(engine, engine, "--headless", "144x120", "--scale", "1.5", "--picture", picture.c_str(), "--",
              bridge, "--", self, "picture-client", ready.c_str(), static_cast<const char *>(nullptr));
        _exit(127);
    }
    int status = 0;
    const auto end = std::chrono::steady_clock::now() + 3s;
    while (!std::filesystem::exists(ready)) {
        CHECK(waitpid(pid, &status, WNOHANG) == 0);
        CHECK(std::chrono::steady_clock::now() < end);
        std::this_thread::sleep_for(2ms);
    }
    CHECK(kill(pid, SIGTERM) == 0);
    CHECK(waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream image(picture, std::ios::binary);
    std::string header;
    constexpr std::string_view expected = "P7\nWIDTH 144\nHEIGHT 120\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    header.resize(expected.size());
    CHECK(image.read(header.data(), header.size()) && header == expected);
    std::vector<Pixel> pixels(width * height);
    CHECK(image.read(reinterpret_cast<char *>(pixels.data()), pixels.size() * sizeof(Pixel)));
    const auto at = [&](int x, int y) { return pixels[y * width + x]; };
    CHECK(at(43, 37) == red && at(100, 82) == red);
    CHECK(at(39, 54) == blue && at(104, 54) == blue);
    CHECK(at(65, 32) == blue && at(65, 87) == blue);
    CHECK(at(26, 54) == black && at(118, 54) == black);
}

struct ScreenSaverCall {
    bool locked()
    {
        if (process < 0) {
            process = fork();
            CHECK(process >= 0);
            if (!process) {
                const int silent = open("/dev/null", O_WRONLY | O_CLOEXEC);
                if (silent >= 0) {
                    dup2(silent, STDERR_FILENO);
                }
                if (available) {
                    execlp("dbus-send", "dbus-send", "--session", "--print-reply", "--reply-timeout=3000",
                           "--dest=org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver.Lock", nullptr);
                } else {
                    execlp("dbus-send", "dbus-send", "--session", "--print-reply", "--reply-timeout=500",
                           "--dest=org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver.GetActive", nullptr);
                }
                _exit(127);
            }
        }
        int status = 0;
        if (waitpid(process, &status, WNOHANG) == process) {
            const bool good = WIFEXITED(status) && WEXITSTATUS(status) == 0;
            CHECK(good || !available);
            called = available;
            available = good;
            process = -1;
        }
        return called;
    }
    bool available = false;
    bool called = false;
    pid_t process = -1;
};

void screenSaverLocks(const char *locker)
{
    World world(false, "default", locker);
    ScreenSaverCall call;
    world.until([&] { return call.locked(); }, true, 5s);
    world.until([&] { return world.engine.desktop().lockState() == 2; }, true, 5s);
    CHECK(world.screen.pixel(40, 40) == black);
}

void lockedBeforeGreeter(const char *locker)
{
    World world;
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) == 0);
    const kdp::UniqueFd ours(pair[0]);
    kdp::UniqueFd theirs(pair[1]);
    const auto number = std::to_string(theirs.get());
    const pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        CHECK(fcntl(theirs.get(), F_SETFD, 0) == 0);
        execl(locker, locker, number.c_str(), static_cast<const char *>(nullptr));
        _exit(127);
    }
    theirs.reset();
    CHECK(session_lock::send(ours.get(), '0'));
    ScreenSaverCall call;
    world.until([&] {
        pollfd ready{ours.get(), POLLIN, 0};
        if (poll(&ready, 1, 0) > 0) {
            const char request = session_lock::receive(ours.get()).type;
            CHECK(request == '+' || request == 'g');
            if (request == 'g') {
                int greeter[2];
                CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, greeter) == 0);
                const kdp::UniqueFd kept(greeter[0]);
                const kdp::UniqueFd given(greeter[1]);
                CHECK(session_lock::send(ours.get(), '2'));
                CHECK(session_lock::send(ours.get(), 'g', given.get()));
            }
        }
        return call.locked();
    }, true, 5s);
    CHECK(kill(child, SIGKILL) == 0);
    CHECK(waitpid(child, nullptr, 0) == child);
}

void hastyLocker(int number)
{
    const kdp::UniqueFd socket(number);
    kdp::UniqueFd greeter;
    bool asked = false;
    for (;;) {
        auto told = session_lock::receive(socket.get());
        if (!told.type) {
            _exit(0);
        }
        if (told.type == '0' && !std::exchange(asked, true)) {
            CHECK(session_lock::send(socket.get(), '+') && session_lock::send(socket.get(), 'g'));
        } else if (told.type == 'g') {
            greeter = std::move(told.descriptor);
        } else if (told.type == '2') {
            CHECK(session_lock::send(socket.get(), '-') && session_lock::send(socket.get(), '-'));
        }
    }
}

void unlockedTwice(const char *self)
{
    World world(false, "default", self);
    world.until([&] { return world.engine.desktop().lockSequence() == 1 && !world.engine.desktop().locked(); }, true, 5s);
    Client client(&world);
    for (int i = 0; i < 100; ++i) {
        world.turn();
        std::this_thread::sleep_for(1ms);
    }
    CHECK(!world.engine.desktop().locked());
}

void supervisedLocker(const std::string &first)
{
    auto engine = kdp::Display::connect("test-supervised-bridge");
    CHECK(engine);
    struct State final : kdp::LockEvents {
        uint32_t value = 99;
        void state(uint32_t shown) override { value = shown; }
    } state;
    const auto lock = engine->allocate_id(kdp::ObjectType::lock);
    engine->listen(lock, &state);
    kdp::connection::get_lock(engine->channel(), 1, lock);
    CHECK(engine->roundtrip(3s));
    const bool replacement = std::filesystem::exists(first);
    if (!replacement) {
        CHECK(state.value == 0);
        kdp::lock::begin(engine->channel(), lock);
        const auto limit = std::chrono::steady_clock::now() + 3s;
        while (state.value != 2) {
            CHECK(std::chrono::steady_clock::now() < limit);
            CHECK(engine->roundtrip(1s));
            std::this_thread::sleep_for(5ms);
        }
    } else {
        CHECK(state.value == 2);
    }
    const std::string ready = replacement ? first + ".replacement" : first;
    const std::string pending = ready + ".tmp";
    {
        std::ofstream pid(pending);
        pid << getpid() << '\n';
        CHECK(pid);
    }
    CHECK(rename(pending.c_str(), ready.c_str()) == 0);
    pause();
}

void lockSupervision(const char *supervisor, const char *self)
{
    World world;
    const std::string file = world.directory.path + "/locker";
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
    const kdp::UniqueFd inherited(pair[1]);
    CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), 15));
    const auto socket = std::to_string(inherited.get());
    const pid_t manager = fork();
    CHECK(manager >= 0);
    if (!manager) {
        CHECK(fcntl(inherited.get(), F_SETFD, 0) == 0);
        CHECK(setenv("KDP_SOCKET", socket.c_str(), 1) == 0);
        execl(supervisor, supervisor, self, "supervised-locker", file.c_str(), static_cast<const char *>(nullptr));
        _exit(127);
    }
    world.until([&] { return std::filesystem::exists(file); }, true, 5s);
    pid_t first = 0;
    CHECK(std::ifstream(file) >> first);
    CHECK(first > 0 && kill(first, SIGKILL) == 0);
    const std::string replacement = file + ".replacement";
    world.until([&] {
        CHECK(world.engine.desktop().locked());
        CHECK(world.screen.pixel(40, 40) == black);
        return std::filesystem::exists(replacement);
    }, true, 5s);
    CHECK(kill(manager, SIGTERM) == 0);
    int status = 0;
    world.until([&] { return waitpid(manager, &status, WNOHANG) == manager; });
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(world.engine.desktop().locked());
}

#include "door.inc"
#include "surfaces.inc"
#include "input.inc"
#include "game_input.inc"
#include "gestures.inc"
#include "tablets.inc"
#include "text_input.inc"
#include "inhibit.inc"
#include "selection.inc"
#include "data_control.inc"
#include "cursor_shape.inc"
#include "drag.inc"
#include "activation.inc"
#include "xdnd.inc"
#include "shadow.inc"
#include "blur.inc"
#include "extensions.inc"
#include "screens.inc"
#include "screencast.inc"
#include "small.inc"
#include "palette.inc"
#include "menu.inc"
#include "sandbox.inc"
#include "errors.inc"
#include "sync.inc"
#include "lifecycle.inc"
#include "screen_edges.inc"
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);
    const std::string_view mode = argv[1];
    if (mode == "lock-supervision") {
        CHECK(argc == 3);
        lockSupervision(argv[2], argv[0]);
    } else if (mode == "door") {
        CHECK(argc == 4);
        supervisedDoor(argv[2], argv[3], argv[0]);
    } else if (mode == "door-server") {
        CHECK(argc == 3);
        doorServer(argv[2]);
    } else if (mode == "supervised-locker") {
        CHECK(argc == 3);
        supervisedLocker(argv[2]);
    } else if (mode == "screen-saver") {
        CHECK(argc == 3);
        screenSaverLocks(argv[2]);
    } else if (mode == "unlocked-twice") {
        unlockedTwice(argv[0]);
    } else if (argc == 2 && mode.find_first_not_of("0123456789") == std::string_view::npos) {
        hastyLocker(std::atoi(argv[1]));
    } else if (mode == "locked-before-greeter") {
        CHECK(argc == 3);
        lockedBeforeGreeter(argv[2]);
    } else if (mode == "picture-client") {
        CHECK(argc == 3);
        pictureClient(argv[2]);
    } else if (mode == "executable") {
        CHECK(argc == 4);
        executable(argv[0], argv[2], argv[3]);
    } else if (mode == "surfaces") {
        surfaces();
    } else if (mode == "input") {
        World world;
        inputAndPopups(world);
        world.clean();
        clipboard(world);
        world.clean();
        dataControl(world);
        world.clean();
    } else if (mode == "text-input") {
        CHECK(argc == 4);
        textInput(argv[2], argv[3]);
    } else if (mode == "tablets") {
        tablets();
    } else if (mode == "gestures") {
        pointerGestures();
    } else if (mode == "game-input") {
        gameInput();
    } else if (mode == "drag") {
        CHECK(argc == 3);
        dragTest(argv[2]);
    } else if (mode == "xdnd") {
        CHECK(argc == 3);
        xdndTest(argv[2]);
    } else if (mode == "shortcut-inhibitor") {
        shortcutInhibitor();
    } else if (mode == "activation") {
        activationTest();
    } else if (mode == "sync") {
        syncTest();
        syncErrors();
    } else if (mode == "old-idle") {
        oldIdleTest();
    } else if (mode == "bell") {
        bellTest();
    } else if (mode == "trusted-activation") {
        trustedActivationTest();
    } else if (mode == "cursor-shape") {
        themedCursor();
    } else if (mode == "shadow") {
        shadows();
    } else if (mode == "blur") {
        blurs();
        contrasts();
        deskHasNoContrast();
    } else if (mode == "screen-settings") {
        screenSettings();
    } else if (mode == "screen-turned") {
        turnedScreen();
    } else if (mode == "two-screens") {
        twoScreens();
    } else if (mode == "screen-edges") {
        screenEdges();
    } else if (mode == "screencast") {
        CHECK(argc == 3);
        const std::string_view which = argv[2];
        which == "window" ? screencastWindow() : which == "screen" ? screencastScreen() : which == "rate" ? screencastRate() : which == "gpu" ? screencastGpu() : screencastTrouble();
    } else if (mode == "extensions") {
        World world;
        dialogs(world);
        world.clean();
        foreignSurfaces(world);
        world.clean();
        foreignParents(world);
        world.clean();
        outputOrder(world);
        world.clean();
        toplevelIcon(world);
        world.clean();
    } else if (mode == "content-type") {
        contentTypeTest();
    } else if (mode == "tearing") {
        tearingTest();
    } else if (mode == "palette") {
        paletteTest();
    } else if (mode == "menu") {
        menuTest();
    } else if (mode == "task-icons") {
        taskIconsTest();
    } else if (mode == "patience") {
        patienceTest();
    } else if (mode == "launches") {
        launchesTest();
    } else if (mode == "alpha") {
        alphaTest();
    } else if (mode == "sandbox") {
        sandboxTest();
    } else if (mode == "key-states") {
        keyStatesTest();
    } else if (mode == "errors") {
        errors();
    } else if (mode == "interruptions") {
        interruptions(argv[0]);
    } else if (mode == "killing") {
        killing(argv[0]);
    } else if (mode == "killed-client") {
        CHECK(argc == 4);
        killedClient(argv[2] == std::string_view("stubborn"), argv[3]);
    } else if (mode == "interrupted-client") {
        CHECK(argc == 4);
        interruptedClient(argv[2], argv[3]);
    } else if (mode == "random") {
        randomRequests();
    } else {
        CHECK(false);
    }
}
