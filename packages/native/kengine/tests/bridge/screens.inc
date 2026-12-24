// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Screen {
    explicit Screen(Client &client)
        : manager(global<kde_output_management_v2>(client, kde_output_management_v2_interface))
    {
        static constexpr auto ignored = [](void *, auto...) {};
        static const kde_output_device_v2_listener deviceListener{
            .geometry = [](void *data, auto *, int32_t left, int32_t top, int32_t, int32_t, int32_t, const char *, const char *, int32_t turn) {
                self(data).x = left;
                self(data).y = top;
                self(data).deviceTurn = turn;
            },
            .current_mode = [](void *data, auto *, kde_output_device_mode_v2 *mode) { self(data).current = mode; },
            .mode = [](void *data, auto *, kde_output_device_mode_v2 *mode) {
                static const kde_output_device_mode_v2_listener listener{
                    .size = [](void *place, auto *, int32_t w, int32_t h) { static_cast<Mode *>(place)->size = {w, h}; },
                    .refresh = [](void *place, auto *, int32_t rate) { static_cast<Mode *>(place)->refresh = rate; },
                    .preferred = [](void *place, auto *) { static_cast<Mode *>(place)->preferred = true; },
                    .removed = ignored,
                };
                kde_output_device_mode_v2_add_listener(mode, &listener, &self(data).modes[mode]);
            },
            .done = [](void *data, auto *) { ++self(data).deviceDone; },
            .scale = [](void *data, auto *, wl_fixed_t factor) { self(data).scale = wl_fixed_to_double(factor); },
            .edid = ignored,
            .enabled = [](void *data, auto *, int32_t on) { self(data).enabled = on; },
            .uuid = [](void *data, auto *, const char *text) { self(data).uuid = text; },
            .serial_number = ignored,
            .eisa_id = ignored,
            .capabilities = ignored,
            .overscan = ignored,
            .vrr_policy = ignored,
            .rgb_range = ignored,
            .name = [](void *data, auto *, const char *text) { self(data).name = text; },
            .high_dynamic_range = ignored,
            .sdr_brightness = ignored,
            .wide_color_gamut = ignored,
            .auto_rotate_policy = ignored,
            .icc_profile_path = ignored,
            .brightness_metadata = ignored,
            .brightness_overrides = ignored,
            .sdr_gamut_wideness = ignored,
            .color_profile_source = ignored,
            .brightness = ignored,
            .color_power_tradeoff = ignored,
            .dimming = ignored,
        };
        device = global<kde_output_device_v2>(client, kde_output_device_v2_interface, [this](kde_output_device_v2 *bound) {
            kde_output_device_v2_add_listener(bound, &deviceListener, this);
        });
        static const wl_output_listener outputListener{
            .geometry = [](void *data, auto *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t turn) { self(data).outputTurn = turn; },
            .mode = [](void *data, auto *, uint32_t, int32_t w, int32_t h, int32_t) { self(data).pixels = {w, h}; },
            .done = [](void *data, auto *) { ++self(data).outputDone; },
            .scale = ignored,
            .name = [](void *data, auto *, const char *text) { self(data).outputName = text; },
            .description = ignored,
        };
        output = global<wl_output>(client, wl_output_interface, [this](wl_output *bound) { wl_output_add_listener(bound, &outputListener, this); });
        auto *outputs = global<zxdg_output_manager_v1>(client, zxdg_output_manager_v1_interface);
        auto *logical = client.keep(zxdg_output_manager_v1_get_xdg_output(outputs, output));
        static const zxdg_output_v1_listener logicalListener{
            .logical_position = ignored,
            .logical_size = [](void *data, auto *, int32_t w, int32_t h) { self(data).room = {w, h}; },
            .done = ignored,
            .name = ignored,
            .description = ignored,
        };
        zxdg_output_v1_add_listener(logical, &logicalListener, this);
        client.wait([&] { return deviceDone && outputDone && room.first; });
    }
    ~Screen()
    {
        for (const auto &[mode, known] : modes) {
            kde_output_device_mode_v2_destroy(mode);
        }
    }
    static Screen &self(void *data)
    {
        return *static_cast<Screen *>(data);
    }
    bool change(Client &client, const std::function<void(kde_output_configuration_v2 *)> &wish)
    {
        struct Answer {
            bool applied = false;
            bool failed = false;
        } answer;
        static const kde_output_configuration_v2_listener listener{
            .applied = [](void *data, auto *) { static_cast<Answer *>(data)->applied = true; },
            .failed = [](void *data, auto *) { static_cast<Answer *>(data)->failed = true; },
            .failure_reason = [](void *, auto...) {},
        };
        auto *wanted = kde_output_management_v2_create_configuration(manager);
        kde_output_configuration_v2_add_listener(wanted, &listener, &answer);
        wish(wanted);
        kde_output_configuration_v2_apply(wanted);
        client.wait([&] { return answer.applied || answer.failed; });
        kde_output_configuration_v2_destroy(wanted);
        CHECK(answer.applied != answer.failed);
        return answer.applied;
    }

    struct Mode {
        std::pair<int, int> size;
        int refresh = 0;
        bool preferred = false;
    };

    kde_output_management_v2 *manager;
    kde_output_device_v2 *device = nullptr;
    wl_output *output = nullptr;
    std::map<kde_output_device_mode_v2 *, Mode> modes;
    kde_output_device_mode_v2 *current = nullptr;
    int x = -1;
    int y = -1;
    int enabled = -1;
    double scale = 0;
    std::string uuid;
    std::string name;
    std::string outputName;
    std::pair<int, int> pixels;
    std::pair<int, int> room;
    int deviceTurn = -1;
    int outputTurn = -1;
    int deviceDone = 0;
    int outputDone = 0;
};

void screenSettings()
{
    World world(false, "default", {}, std::nullopt);
    Client client(&world);
    Screen screen(client);
    CHECK(!screen.name.empty() && screen.name == screen.outputName && !screen.uuid.empty());
    CHECK(screen.enabled == 1 && screen.scale == 1 && screen.x == 0 && screen.y == 0);
    CHECK(screen.current && screen.modes.contains(screen.current));
    const auto &mode = screen.modes.at(screen.current);
    CHECK(mode.size == std::pair(width, height) && mode.refresh == 60000 && mode.preferred);
    CHECK(screen.pixels == mode.size && screen.room == mode.size);

    const auto scaleTo = [&](double factor) {
        return screen.change(client, [&](auto *wanted) { kde_output_configuration_v2_scale(wanted, screen.device, wl_fixed_from_double(factor)); });
    };
    const int before = screen.outputDone;
    CHECK(scaleTo(1.5));
    client.wait([&] { return screen.scale == 1.5 && screen.outputDone > before && screen.room.first != width; });
    CHECK(screen.room == std::pair(width * 2 / 3, height * 2 / 3));
    CHECK(screen.pixels == std::pair(width, height));

    CHECK(scaleTo(900));
    client.wait([&] { return screen.scale == 5; });
    CHECK(scaleTo(1.5));
    client.wait([&] { return screen.scale == 1.5; });
    CHECK(!screen.change(client, [&](auto *wanted) { kde_output_configuration_v2_enable(wanted, screen.device, 0); }));
    client.sync();
    CHECK(screen.scale == 1.5 && screen.enabled == 1);
    CHECK(scaleTo(1));
    client.wait([&] { return screen.scale == 1 && screen.room == std::pair(width, height); });
}

void turnedScreen()
{
    World world(false, "default", {}, std::nullopt);
    Client client(&world);
    Screen screen(client);
    int preferred = -1;
    wl_surface *surface = client.keep(wl_compositor_create_surface(client.compositor));
    static constexpr auto ignored = [](void *, auto...) {};
    static const wl_surface_listener listener{
        .enter = ignored,
        .leave = ignored,
        .preferred_buffer_scale = ignored,
        .preferred_buffer_transform = [](void *data, auto *, uint32_t turn) { *static_cast<int *>(data) = static_cast<int>(turn); },
    };
    wl_surface_add_listener(surface, &listener, &preferred);
    client.wait([&] { return preferred == 0; });
    CHECK(screen.deviceTurn == 0 && screen.outputTurn == 0);

    const auto turnTo = [&](int32_t turn) {
        const int before = screen.outputDone;
        CHECK(screen.change(client, [&](auto *wanted) { kde_output_configuration_v2_transform(wanted, screen.device, turn); }));
        client.wait([&] { return screen.deviceTurn == turn && screen.outputTurn == turn && preferred == turn && screen.outputDone > before; });
        CHECK(screen.pixels == std::pair(width, height));
        CHECK(screen.room == (turn % 2 ? std::pair(height, width) : std::pair(width, height)));
    };
    for (const int32_t turn : {1, 2, 3, 4, 5, 0}) {
        turnTo(turn);
    }
    turnTo(3);
    CHECK(screen.change(client, [&](auto *wanted) { kde_output_configuration_v2_scale(wanted, screen.device, wl_fixed_from_double(2)); }));
    client.wait([&] { return screen.scale == 2 && screen.room == std::pair(height / 2, width / 2); });
    CHECK(screen.deviceTurn == 3 && screen.outputTurn == 3 && screen.pixels == std::pair(width, height));
    CHECK(screen.change(client, [&](auto *wanted) { kde_output_configuration_v2_transform(wanted, screen.device, 77); }));
    client.wait([&] { return screen.deviceTurn == 0; });
}

void twoScreens()
{
    World world(false, "default", {}, std::nullopt);
    world.screen.plugBeside({.width = 200, .height = 100, .refresh = 50000});
    Client client(&world);
    struct Monitors {
        std::map<std::string, wl_output *> named;
        std::vector<std::pair<uint32_t, uint32_t>> globals;
        std::string last;
    } monitors;
    static constexpr auto ignored = [](void *, auto...) {};
    static const wl_output_listener outputListener{
        .geometry = ignored,
        .mode = ignored,
        .done = ignored,
        .scale = ignored,
        .name = [](void *data, wl_output *output, const char *text) { static_cast<Monitors *>(data)->named[text] = output; },
        .description = ignored,
    };
    static const wl_registry_listener registryListener{
        .global = [](void *data, wl_registry *, uint32_t name, const char *type, uint32_t version) {
            if (std::string_view(type) == wl_output_interface.name) {
                static_cast<Monitors *>(data)->globals.emplace_back(name, version);
            }
        },
        .global_remove = ignored,
    };
    auto *registry = client.keep(wl_display_get_registry(client.display));
    wl_registry_add_listener(registry, &registryListener, &monitors);
    client.sync();
    CHECK(monitors.globals.size() == 2);
    const auto bindOutput = [&](size_t which) {
        const auto [name, version] = monitors.globals[which];
        auto *output = client.keep(static_cast<wl_output *>(wl_registry_bind(registry, name, &wl_output_interface, version)));
        wl_output_add_listener(output, &outputListener, &monitors);
        return output;
    };
    wl_output *const left = bindOutput(0);
    wl_output *const right = bindOutput(1);
    client.sync();
    CHECK(monitors.named.size() == 2 && monitors.named.at("HEADLESS-1") == left && monitors.named.at("HEADLESS-2") == right);

    struct Seen {
        std::vector<wl_output *> on;
        int turn = -1;
        int scale = 0;
    };
    static const wl_surface_listener surfaceListener{
        .enter = [](void *data, auto *, wl_output *output) {
            auto &on = static_cast<Seen *>(data)->on;
            CHECK(std::ranges::find(on, output) == on.end());
            on.push_back(output);
        },
        .leave = [](void *data, auto *, wl_output *output) { CHECK(std::erase(static_cast<Seen *>(data)->on, output) == 1); },
        .preferred_buffer_scale = [](void *data, auto *, int32_t scale) { static_cast<Seen *>(data)->scale = scale; },
        .preferred_buffer_transform = [](void *data, auto *, uint32_t turn) { static_cast<Seen *>(data)->turn = static_cast<int>(turn); },
    };
    using Outputs = std::vector<wl_output *>;
    Window window(client);
    Seen seen;
    Seen inner;
    Seen late;
    wl_surface_add_listener(window.surface, &surfaceListener, &seen);
    auto *child = client.surface();
    wl_surface_add_listener(child, &surfaceListener, &inner);
    client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
    window.configure(client);
    CHECK(seen.on.empty());
    Buffer picture(client, 40, 30, redWord);
    picture.commit(window.surface);
    client.wait([&] { return seen.on == Outputs{left} && inner.on == Outputs{left}; });

    auto &desktop = world.engine.desktop();
    const kengine::WindowId id = desktop.focused();
    desktop.setRect(id, {width + 20, 10, 40, 30});
    client.wait([&] { return seen.on == Outputs{right} && inner.on == Outputs{right}; });
    auto *young = client.surface();
    wl_surface_add_listener(young, &surfaceListener, &late);
    client.keep(wl_subcompositor_get_subsurface(client.subcompositor, young, window.surface));
    client.wait([&] { return late.on == Outputs{right}; });

    auto *presentation = global<wp_presentation>(client, wp_presentation_interface);
    const auto shownOn = [&] {
        wl_output *on = nullptr;
        bool done = false;
        std::pair<wl_output *&, bool &> answer{on, done};
        auto *feedback = wp_presentation_feedback(presentation, window.surface);
        static const wp_presentation_feedback_listener listener{
            .sync_output = [](void *data, auto *, wl_output *output) { static_cast<decltype(answer) *>(data)->first = output; },
            .presented = [](void *data, auto *, auto...) { static_cast<decltype(answer) *>(data)->second = true; },
            .discarded = [](void *data, auto *) { static_cast<decltype(answer) *>(data)->second = true; },
        };
        wp_presentation_feedback_add_listener(feedback, &listener, &answer);
        picture.commit(window.surface);
        client.wait([&] { return done; });
        wp_presentation_feedback_destroy(feedback);
        return on;
    };
    CHECK(shownOn() == right);
    desktop.setRect(id, {width - 25, 10, 40, 30});
    client.wait([&] { return seen.on == Outputs{right, left} && inner.on == seen.on; });
    CHECK(shownOn() == left);
    wl_output *const again = bindOutput(1);
    client.wait([&] { return seen.on == Outputs{right, left, again}; });
    client.forget(again);
    wl_output_release(again);
    std::erase(seen.on, again);
    std::erase(inner.on, again);
    std::erase(late.on, again);

    desktop.setRect(id, {width + 20, 10, 40, 30});
    client.wait([&] { return seen.on == Outputs{right}; });
    Screen screen(client);
    CHECK(screen.name == "HEADLESS-2");
    const auto only = [&](const Seen &surface, wl_output *output) {
        return std::ranges::count(surface.on, left) + std::ranges::count(surface.on, right) == 1 && std::ranges::count(surface.on, output) == 1;
    };
    CHECK(seen.turn == 0 && seen.scale == 1);
    CHECK(screen.change(client, [&](auto *wanted) {
        kde_output_configuration_v2_transform(wanted, screen.device, 1);
        kde_output_configuration_v2_scale(wanted, screen.device, wl_fixed_from_double(1.5));
    }));
    client.wait([&] { return seen.turn == 1 && seen.scale == 2 && inner.turn == 1 && inner.scale == 2; });
    desktop.setRect(id, {10, 10, 40, 30});
    client.wait([&] { return only(seen, left) && seen.turn == 0 && seen.scale == 1 && inner.turn == 0 && inner.scale == 1; });
    desktop.setRect(id, {width + 5, 10, 40, 30});
    client.wait([&] { return only(seen, right) && seen.turn == 1 && seen.scale == 2; });

    Seen pointer;
    auto *cursor = client.surface();
    wl_surface_add_listener(cursor, &surfaceListener, &pointer);
    Input input(client);
    const auto place = desktop.place(id);
    kengine::Rect all;
    for (const auto &[name, each] : desktop.screens()) {
        all = all.united(each.area);
    }
    kengine::Manners manners;
    manners.crossing = 0;
    manners.cornersHold = false;
    desktop.setManners(manners);
    world.screen.input().pointerPlaced(world.now, (place->x + 10) / all.width, (place->y + 10) / all.height);
    client.wait([&] { return input.under == window.surface; });
    wl_pointer_set_cursor(input.pointer, input.enterSerial, cursor, 0, 0);
    client.wait([&] { return only(pointer, right) && pointer.scale == 2; });

    world.screen.unplugBeside();
    client.wait([&] { return only(seen, left) && only(inner, left) && seen.turn == 0 && seen.scale == 1; });
}
