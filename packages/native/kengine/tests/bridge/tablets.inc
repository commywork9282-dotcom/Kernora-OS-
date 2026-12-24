// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct TabletLog {
    explicit TabletLog(Client &owner) : client(owner)
    {
        auto *seat = client.keep(zwp_tablet_manager_v2_get_tablet_seat(client.tabletManager, client.seat));
        static const zwp_tablet_seat_v2_listener listener{
            [](void *data, zwp_tablet_seat_v2 *, zwp_tablet_v2 *device) { static_cast<TabletLog *>(data)->add(device); },
            [](void *data, zwp_tablet_seat_v2 *, zwp_tablet_tool_v2 *tool) { static_cast<TabletLog *>(data)->add(tool); },
            [](void *data, zwp_tablet_seat_v2 *, zwp_tablet_pad_v2 *pad) { static_cast<TabletLog *>(data)->add(pad); },
        };
        zwp_tablet_seat_v2_add_listener(seat, &listener, this);
    }

    void add(zwp_tablet_v2 *object)
    {
        ++devices;
        tablet = client.keep(object);
        static const zwp_tablet_v2_listener listener{
            .name = [](void *, zwp_tablet_v2 *, const char *name) { CHECK(std::string_view(name) == "Test tablet"); },
            .id = [](void *, zwp_tablet_v2 *, uint32_t vendor, uint32_t product) { CHECK(vendor == 12 && product == 34); },
            .path = [](void *, zwp_tablet_v2 *, const char *path) { CHECK(std::string_view(path) == "/dev/input/event42"); },
            .done = [](void *d, zwp_tablet_v2 *) { ++static_cast<TabletLog *>(d)->devicesReady; },
            .removed = [](void *d, zwp_tablet_v2 *) { ++static_cast<TabletLog *>(d)->devicesRemoved; },
            .bustype = [](void *, zwp_tablet_v2 *, uint32_t) {},
        };
        zwp_tablet_v2_add_listener(object, &listener, this);
    }

    void add(zwp_tablet_tool_v2 *object)
    {
        ++tools;
        lastTool = client.keep(object);
        static const zwp_tablet_tool_v2_listener listener{
            .type = [](void *d, zwp_tablet_tool_v2 *, uint32_t type) { static_cast<TabletLog *>(d)->types.push_back(type); },
            .hardware_serial = [](void *, zwp_tablet_tool_v2 *, uint32_t hi, uint32_t lo) { CHECK(hi == 2 && lo == 17); },
            .hardware_id_wacom = [](void *, zwp_tablet_tool_v2 *, uint32_t hi, uint32_t lo) { CHECK(hi == 3 && lo == 18); },
            .capability = [](void *d, zwp_tablet_tool_v2 *, uint32_t cap) { static_cast<TabletLog *>(d)->capabilities.push_back(cap); },
            .done = [](void *d, zwp_tablet_tool_v2 *) { ++static_cast<TabletLog *>(d)->toolsReady; },
            .removed = [](void *d, zwp_tablet_tool_v2 *) { ++static_cast<TabletLog *>(d)->toolsRemoved; },
            .proximity_in = [](void *d, zwp_tablet_tool_v2 *, uint32_t serial, zwp_tablet_v2 *device, wl_surface *surface) {
                auto &log = *static_cast<TabletLog *>(d);
                CHECK(serial && device == log.tablet && surface == log.target);
                log.proximity = serial;
                ++log.entries;
            },
            .proximity_out = [](void *d, zwp_tablet_tool_v2 *) { ++static_cast<TabletLog *>(d)->exits; },
            .down = [](void *d, zwp_tablet_tool_v2 *, uint32_t serial) { CHECK(serial); ++static_cast<TabletLog *>(d)->downs; },
            .up = [](void *d, zwp_tablet_tool_v2 *) { ++static_cast<TabletLog *>(d)->ups; },
            .motion = [](void *d, zwp_tablet_tool_v2 *, wl_fixed_t x, wl_fixed_t y) {
                static_cast<TabletLog *>(d)->motion = {x, y};
            },
            .pressure = [](void *d, zwp_tablet_tool_v2 *, uint32_t amount) { static_cast<TabletLog *>(d)->pressure = amount; },
            .distance = [](void *, zwp_tablet_tool_v2 *, uint32_t) { CHECK(false); },
            .tilt = [](void *d, zwp_tablet_tool_v2 *, wl_fixed_t x, wl_fixed_t y) { static_cast<TabletLog *>(d)->tilt = {x, y}; },
            .rotation = [](void *, zwp_tablet_tool_v2 *, wl_fixed_t) { CHECK(false); },
            .slider = [](void *, zwp_tablet_tool_v2 *, int32_t) { CHECK(false); },
            .wheel = [](void *, zwp_tablet_tool_v2 *, wl_fixed_t, int32_t) { CHECK(false); },
            .button = [](void *d, zwp_tablet_tool_v2 *, uint32_t serial, uint32_t button, uint32_t state) {
                CHECK(serial);
                static_cast<TabletLog *>(d)->buttons.emplace_back(button, state);
            },
            .frame = [](void *d, zwp_tablet_tool_v2 *, uint32_t) { ++static_cast<TabletLog *>(d)->frames; },
        };
        zwp_tablet_tool_v2_add_listener(object, &listener, this);
    }

    void add(zwp_tablet_pad_v2 *object)
    {
        ++pads;
        client.keep(object);
        static const zwp_tablet_pad_v2_listener listener{
            .group = [](void *data, zwp_tablet_pad_v2 *, zwp_tablet_pad_group_v2 *group) {
                auto &log = *static_cast<TabletLog *>(data);
                log.client.keep(group);
                static const zwp_tablet_pad_group_v2_listener groups{
                    .buttons = [](void *, zwp_tablet_pad_group_v2 *, wl_array *list) {
                        CHECK(list->size == 2 * sizeof(uint32_t));
                        const auto *numbers = static_cast<const uint32_t *>(list->data);
                        CHECK(numbers[0] == 0 && numbers[1] == 1);
                    },
                    .ring = [](void *, zwp_tablet_pad_group_v2 *, zwp_tablet_pad_ring_v2 *) { CHECK(false); },
                    .strip = [](void *, zwp_tablet_pad_group_v2 *, zwp_tablet_pad_strip_v2 *) { CHECK(false); },
                    .modes = [](void *, zwp_tablet_pad_group_v2 *, uint32_t modes) { CHECK(modes == 2); },
                    .done = [](void *d, zwp_tablet_pad_group_v2 *) { ++static_cast<TabletLog *>(d)->groupsReady; },
                    .mode_switch = [](void *d, zwp_tablet_pad_group_v2 *, uint32_t, uint32_t serial, uint32_t mode) {
                        CHECK(serial && mode == 1);
                        ++static_cast<TabletLog *>(d)->modeSwitches;
                    },
                    .dial = [](void *, zwp_tablet_pad_group_v2 *, zwp_tablet_pad_dial_v2 *) { CHECK(false); },
                };
                zwp_tablet_pad_group_v2_add_listener(group, &groups, data);
            },
            .path = [](void *, zwp_tablet_pad_v2 *, const char *) {},
            .buttons = [](void *, zwp_tablet_pad_v2 *, uint32_t count) { CHECK(count == 2); },
            .done = [](void *d, zwp_tablet_pad_v2 *) { ++static_cast<TabletLog *>(d)->padsReady; },
            .button = [](void *d, zwp_tablet_pad_v2 *, uint32_t, uint32_t button, uint32_t state) {
                static_cast<TabletLog *>(d)->padButtons.emplace_back(button, state);
            },
            .enter = [](void *d, zwp_tablet_pad_v2 *, uint32_t serial, zwp_tablet_v2 *device, wl_surface *surface) {
                auto &log = *static_cast<TabletLog *>(d);
                CHECK(serial && device == log.tablet && surface == log.target);
                ++log.padEntries;
            },
            .leave = [](void *d, zwp_tablet_pad_v2 *, uint32_t serial, wl_surface *surface) {
                auto &log = *static_cast<TabletLog *>(d);
                CHECK(serial && surface == log.target);
                ++log.padExits;
            },
            .removed = [](void *d, zwp_tablet_pad_v2 *) { ++static_cast<TabletLog *>(d)->padsRemoved; },
        };
        zwp_tablet_pad_v2_add_listener(object, &listener, this);
    }

    Client &client;
    wl_surface *target = nullptr;
    zwp_tablet_v2 *tablet = nullptr;
    zwp_tablet_tool_v2 *lastTool = nullptr;
    uint32_t proximity = 0;
    int devices = 0, devicesReady = 0, devicesRemoved = 0;
    int tools = 0, toolsReady = 0, toolsRemoved = 0;
    int pads = 0, padsReady = 0, padsRemoved = 0;
    int groupsReady = 0, modeSwitches = 0, padEntries = 0, padExits = 0;
    int entries = 0, exits = 0, downs = 0, ups = 0, frames = 0;
    uint32_t pressure = 0;
    std::array<wl_fixed_t, 2> tilt{}, motion{};
    std::vector<uint32_t> types, capabilities;
    std::vector<std::pair<uint32_t, uint32_t>> buttons, padButtons;
};

void tablets()
{
    using kengine::TabletPhase;
    World world;
    Client client(&world);
    Input pointer(client);
    CHECK(client.tabletManager);
    TabletLog log(client);
    client.answered();
    CHECK(log.devices == 0 && log.tools == 0 && log.pads == 0);

    Window window(client);
    log.target = window.surface;
    window.configure(client);
    Buffer base(client, 70, 56, redWord);
    painted(client, window.surface, base);
    client.answered();

    auto &input = static_cast<kengine::SeatActivity &>(world.engine);
    input.tabletDevice({1, 1, kengine::TabletPenDevice, 12, 34, 0, "Test tablet", "/dev/input/event42", {}});
    input.tabletDevice({2, 1, kengine::TabletPadDevice, 12, 34, 2, "Test pad", "/dev/input/event43", {2, 0, 2, 0, 0, 0, 1}});
    client.wait([&] { return log.devicesReady == 1 && log.padsReady == 1; });
    CHECK(log.devices == 1 && log.pads == 1 && log.groupsReady == 1 && log.tools == 0);

    const auto area = world.focused();
    const kengine::Point position{(area.x + 8) / (width - 1), (area.y + 16) / (height - 1)};
    input.tabletTool({1, 1, ZWP_TABLET_TOOL_V2_TYPE_PEN, (2ull << 32) | 17, (3ull << 32) | 18,
                      kengine::TabletPressure | kengine::TabletTilt});
    input.tabletInput({world.now, 1, 1, TabletPhase::ProximityIn, position});
    input.tabletInput({world.now, 1, 1, TabletPhase::Down, position, 0.5f, -20, 16});
    client.wait([&] { return log.frames == 2; });
    CHECK(log.downs == 1 && log.entries == 1 && log.toolsReady == 1);
    CHECK(log.types == std::vector<uint32_t>{ZWP_TABLET_TOOL_V2_TYPE_PEN});
    CHECK(log.capabilities == std::vector<uint32_t>{ZWP_TABLET_TOOL_V2_CAPABILITY_PRESSURE, ZWP_TABLET_TOOL_V2_CAPABILITY_TILT});
    CHECK(log.pressure == 32768 && log.tilt == std::array<wl_fixed_t, 2>{wl_fixed_from_int(-20), wl_fixed_from_int(16)});
    CHECK(log.motion == std::array<wl_fixed_t, 2>{wl_fixed_from_int(8), wl_fixed_from_int(16)});

    auto *cursor = client.surface();
    Buffer picture(client, 6, 6, blueWord);
    const int x = area.x + 8;
    const int y = area.y + 16;
    const auto cursorHidden = [&] {
        auto &desktop = world.engine.desktop();
        const auto frame = desktop.scene().frame({{0, 0, width, height}, 1}, world.now);
        return desktop.cursorStart(frame) == frame.items.size();
    };
    const uint32_t originalProximity = log.proximity;
    zwp_tablet_tool_v2_set_cursor(log.lastTool, originalProximity, cursor, 2, 3);
    painted(client, cursor, picture);
    world.until([&] { return world.screen.pixel(x - 2, y - 3) == blue; });
    CHECK(world.screen.pixel(x - 3, y - 3) == red);
    zwp_tablet_tool_v2_set_cursor(log.lastTool, originalProximity, nullptr, 0, 0);
    client.answered();
    world.until([&] { return cursorHidden() && world.screen.pixel(x - 2, y - 3) == red; });
    zwp_tablet_tool_v2_set_cursor(log.lastTool, originalProximity, cursor, 2, 3);

    const kengine::Point moved{(x + 20.0f) / (width - 1), (y + 12.0f) / (height - 1)};
    input.tabletInput({world.now, 1, 1, TabletPhase::Motion, moved});
    client.wait([&] { return log.frames == 3; });
    world.until([&] { return world.screen.pixel(x + 19, y + 10) == blue; });
    CHECK(world.screen.pixel(x - 2, y - 3) == red);

    input.tabletInput({world.now, 1, 1, TabletPhase::Button, moved, 0, 0, 0, BTN_STYLUS, true});
    input.tabletInput({world.now, 1, 1, TabletPhase::Button, moved, 0, 0, 0, BTN_STYLUS, false});
    input.tabletInput({world.now, 1, 1, TabletPhase::Up, moved});
    input.tabletInput({world.now, 1, 1, TabletPhase::ProximityOut});
    client.wait([&] { return log.frames == 7; });
    world.until([&] { return cursorHidden() && world.screen.pixel(x + 19, y + 10) == red; });
    CHECK(log.buttons == std::vector<std::pair<uint32_t, uint32_t>>{{BTN_STYLUS, 1}, {BTN_STYLUS, 0}});
    CHECK(log.ups == 1 && log.exits == 1);

    struct Picker : kengine::DeskWatcher {
        void windowChanged(kengine::WindowId, const kengine::WindowInfo *, const kengine::WindowInfo &) override {}
        void windowClosed(kengine::WindowId) override {}
        void stackChanged(const std::vector<kengine::WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const kengine::Rect &) override {}
        void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
        void windowPicked(kengine::WindowId window, kengine::Point at) override
        {
            ++calls;
            chosen = window;
            point = at;
        }
        int calls = 0;
        kengine::WindowId chosen = 0;
        kengine::Point point{};
    } picker;
    const auto expected = world.engine.desktop().focused();
    world.engine.desktop().pickWindow(picker, 8);
    input.tabletInput({world.now, 1, 1, TabletPhase::ProximityIn, position});
    input.tabletInput({world.now, 1, 1, TabletPhase::Down, position});
    CHECK(picker.calls == 0);
    input.tabletInput({world.now, 1, 1, TabletPhase::Up, moved});
    input.tabletInput({world.now, 1, 1, TabletPhase::ProximityOut});
    client.answered();
    CHECK(picker.calls == 1 && picker.chosen == expected);
    CHECK(std::abs(picker.point.x - (x + 20)) < 0.01f && std::abs(picker.point.y - (y + 12)) < 0.01f);
    CHECK(log.frames == 7 && pointer.buttons.empty());

    input.tabletTool({2, 1, ZWP_TABLET_TOOL_V2_TYPE_ERASER, 0, 0, kengine::TabletPressure});
    input.tabletInput({world.now, 1, 2, TabletPhase::ProximityIn, position});
    input.tabletInput({world.now, 2, 0, TabletPhase::PadButton, {}, 0, 0, 0, 1, true, 0, 1});
    input.tabletInput({world.now, 2, 0, TabletPhase::PadButton, {}, 0, 0, 0, 1, false, 0, 1});
    client.wait([&] { return log.entries == 2 && log.padButtons.size() == 2; });
    CHECK(log.toolsReady == 2 && log.types.back() == ZWP_TABLET_TOOL_V2_TYPE_ERASER);
    zwp_tablet_tool_v2_set_cursor(log.lastTool, originalProximity, cursor, 2, 3);
    client.answered();
    CHECK(world.screen.pixel(x - 2, y - 3) != blue);
    CHECK(log.padEntries == 1 && log.modeSwitches == 1);
    CHECK(log.padButtons == std::vector<std::pair<uint32_t, uint32_t>>{{1, 1}, {1, 0}});

    input.tabletRemoved(1);
    input.tabletRemoved(2);
    client.wait([&] { return log.devicesRemoved == 1 && log.padsRemoved == 1; });
    CHECK(log.toolsRemoved == 2 && log.exits == 2 && log.padExits == 1);
}
