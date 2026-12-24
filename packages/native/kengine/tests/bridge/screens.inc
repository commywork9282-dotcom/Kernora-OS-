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
