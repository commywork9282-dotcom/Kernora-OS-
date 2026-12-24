// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct TextLog {
    uint32_t entered = 0;
    wl_surface *surface = nullptr;
    uint32_t applicationSerial = 0;
    std::vector<std::string> commits;
    std::string preedit;
    int32_t cursor = -2;
    uint32_t before = 0;
    uint32_t after = 0;
};

unsigned bridgeSleeps(pid_t tid)
{
    std::ifstream status("/proc/self/task/" + std::to_string(tid) + "/status");
    std::string field;
    while (status >> field) {
        if (field == "voluntary_ctxt_switches:") {
            unsigned count = 0;
            CHECK(status >> count);
            return count;
        }
        std::getline(status, field);
    }
    CHECK(false);
    return 0;
}

void textInput(std::string_view version, const char *program)
{
    Directory configuration;
    CHECK(setenv("XDG_CONFIG_HOME", configuration.path.c_str(), 1) == 0);
    World world;
    if (version == "3") {
        const auto before = bridgeSleeps(world.workerTid);
        std::this_thread::sleep_for(1100ms);
        CHECK(bridgeSleeps(world.workerTid) <= before + 1);
    }
    Client client(&world);
    Window window(client);
    Input input(client);
    TextLog log;
    const uint32_t greeterNumber = world.connections;
    zwp_text_input_v3 *three = nullptr;
    struct Managers {
        zwp_text_input_manager_v1 *one = nullptr;
        zwp_text_input_manager_v2 *two = nullptr;
        zwp_text_input_manager_v3 *three = nullptr;
        Client &client;
    } managers{nullptr, nullptr, nullptr, client};
    auto *registry = client.keep(wl_display_get_registry(client.display));
    static const wl_registry_listener globals{
        [](void *data, wl_registry *reg, uint32_t id, const char *interface, uint32_t number) {
            auto &known = *static_cast<Managers *>(data);
            CHECK(std::string_view(interface) != "zwp_input_method_v1" && std::string_view(interface) != "zwp_input_panel_v1");
            known.client.bind(reg, id, interface, number, zwp_text_input_manager_v1_interface, known.one);
            known.client.bind(reg, id, interface, number, zwp_text_input_manager_v2_interface, known.two);
            known.client.bind(reg, id, interface, number, zwp_text_input_manager_v3_interface, known.three);
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registry, &globals, &managers);
    client.sync();
    CHECK(managers.one && managers.two && managers.three);
    window.configure(client);
    Buffer base(client, 50, 48, redWord);
    painted(client, window.surface, base);
    client.wait([&] { return input.focus == window.surface; });

    const auto reported = [&](uint32_t state) {
        world.until([&] { return world.engine.desktop().virtualKeyboardState() == state; });
    };
    if (version == "1") {
        auto *object = client.keep(zwp_text_input_manager_v1_create_text_input(managers.one));
        static const zwp_text_input_v1_listener listener{
            .enter = [](void *data, zwp_text_input_v1 *, wl_surface *surface) { static_cast<TextLog *>(data)->surface = surface; },
            .leave = [](void *, zwp_text_input_v1 *) {},
            .modifiers_map = [](void *, zwp_text_input_v1 *, wl_array *) {},
            .input_panel_state = [](void *, zwp_text_input_v1 *, uint32_t) {},
            .preedit_string = [](void *data, zwp_text_input_v1 *, uint32_t serial, const char *text, const char *fallback) {
                CHECK(serial == 42 && std::string_view(fallback) == "xy");
                static_cast<TextLog *>(data)->preedit = text;
            },
            .preedit_styling = [](void *, zwp_text_input_v1 *, uint32_t, uint32_t, uint32_t) {},
            .preedit_cursor = [](void *data, zwp_text_input_v1 *, int32_t index) { static_cast<TextLog *>(data)->cursor = index; },
            .commit_string = [](void *data, zwp_text_input_v1 *, uint32_t serial, const char *text) {
                CHECK(serial == 42);
                static_cast<TextLog *>(data)->commits.emplace_back(text);
            },
            .cursor_position = [](void *, zwp_text_input_v1 *, int32_t, int32_t) {},
            .delete_surrounding_text = [](void *data, zwp_text_input_v1 *, int32_t index, uint32_t count) {
                CHECK(index == -1 && count == 2);
                auto &seen = *static_cast<TextLog *>(data);
                seen.before = 1;
                seen.after = 1;
            },
            .keysym = [](void *, zwp_text_input_v1 *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {},
            .language = [](void *, zwp_text_input_v1 *, uint32_t, const char *) {},
            .text_direction = [](void *, zwp_text_input_v1 *, uint32_t, uint32_t) {},
        };
        zwp_text_input_v1_add_listener(object, &listener, &log);
        zwp_text_input_v1_set_surrounding_text(object, "abc", 2, 2);
        zwp_text_input_v1_commit_state(object, 42);
        zwp_text_input_v1_activate(object, client.seat, window.surface);
    } else if (version == "2") {
        auto *object = client.keep(zwp_text_input_manager_v2_get_text_input(managers.two, client.seat));
        static const zwp_text_input_v2_listener listener{
            .enter = [](void *data, zwp_text_input_v2 *, uint32_t serial, wl_surface *surface) {
                auto &seen = *static_cast<TextLog *>(data);
                seen.entered = serial;
                seen.surface = surface;
            },
            .leave = [](void *, zwp_text_input_v2 *, uint32_t, wl_surface *) {},
            .input_panel_state = [](void *, zwp_text_input_v2 *, uint32_t, int32_t, int32_t, int32_t, int32_t) {},
            .preedit_string = [](void *data, zwp_text_input_v2 *, const char *text, const char *fallback) {
                CHECK(std::string_view(fallback) == "xy");
                static_cast<TextLog *>(data)->preedit = text;
            },
            .preedit_styling = [](void *, zwp_text_input_v2 *, uint32_t, uint32_t, uint32_t) {},
            .preedit_cursor = [](void *data, zwp_text_input_v2 *, int32_t index) { static_cast<TextLog *>(data)->cursor = index; },
            .commit_string = [](void *data, zwp_text_input_v2 *, const char *text) { static_cast<TextLog *>(data)->commits.emplace_back(text); },
            .cursor_position = [](void *, zwp_text_input_v2 *, int32_t, int32_t) {},
            .delete_surrounding_text = [](void *data, zwp_text_input_v2 *, uint32_t before, uint32_t after) {
                auto &seen = *static_cast<TextLog *>(data);
                seen.before = before;
                seen.after = after;
            },
            .modifiers_map = [](void *, zwp_text_input_v2 *, wl_array *) {},
            .keysym = [](void *, zwp_text_input_v2 *, uint32_t, uint32_t, uint32_t, uint32_t) {},
            .language = [](void *, zwp_text_input_v2 *, const char *) {},
            .text_direction = [](void *, zwp_text_input_v2 *, uint32_t) {},
            .configure_surrounding_text = [](void *, zwp_text_input_v2 *, int32_t, int32_t) {},
            .input_method_changed = [](void *, zwp_text_input_v2 *, uint32_t, uint32_t) {},
        };
        zwp_text_input_v2_add_listener(object, &listener, &log);
        client.wait([&] { return log.entered != 0; });
        reported(8);
        zwp_text_input_v2_enable(object, window.surface);
        zwp_text_input_v2_update_state(object, log.entered, ZWP_TEXT_INPUT_V2_UPDATE_STATE_CHANGE);
        client.answered();
        reported(10);
        zwp_text_input_v2_disable(object, window.surface);
        client.answered();
        reported(8);
        zwp_text_input_v2_enable(object, window.surface);
        zwp_text_input_v2_set_surrounding_text(object, "abc", 2, 2);
        zwp_text_input_v2_update_state(object, log.entered, ZWP_TEXT_INPUT_V2_UPDATE_STATE_CHANGE);
    } else {
        CHECK(version == "3");
        auto *object = client.keep(zwp_text_input_manager_v3_get_text_input(managers.three, client.seat));
        three = object;
        static const zwp_text_input_v3_listener listener{
            .enter = [](void *data, zwp_text_input_v3 *, wl_surface *surface) { static_cast<TextLog *>(data)->surface = surface; },
            .leave = [](void *, zwp_text_input_v3 *, wl_surface *) {},
            .preedit_string = [](void *data, zwp_text_input_v3 *, const char *text, int32_t begin, int32_t end) {
                CHECK(begin == end);
                auto &seen = *static_cast<TextLog *>(data);
                seen.preedit = text;
                seen.cursor = begin;
            },
            .commit_string = [](void *data, zwp_text_input_v3 *, const char *text) { static_cast<TextLog *>(data)->commits.emplace_back(text); },
            .delete_surrounding_text = [](void *data, zwp_text_input_v3 *, uint32_t before, uint32_t after) {
                auto &seen = *static_cast<TextLog *>(data);
                seen.before = before;
                seen.after = after;
            },
            .done = [](void *data, zwp_text_input_v3 *, uint32_t serial) { static_cast<TextLog *>(data)->applicationSerial = serial; },
        };
        zwp_text_input_v3_add_listener(object, &listener, &log);
        client.wait([&] { return log.surface != nullptr; });
        zwp_text_input_v3_enable(object);
        zwp_text_input_v3_set_surrounding_text(object, "abc", 2, 2);
        zwp_text_input_v3_commit(object);
    }

    client.answered();
    CHECK(log.surface == window.surface && log.commits.empty());
    reported(version == "1" ? 2 : 10);
    auto &source = world.screen.input();
    const auto type = [&](uint32_t code) {
        source.keyChanged(world.now, code, true);
        source.keyChanged(world.now, code, false);
    };
    type(KEY_Z);
    client.wait([&] { return input.keys.size() == 2; });
    CHECK(input.keys == std::vector<std::pair<uint32_t, uint32_t>>{{KEY_Z, 1}, {KEY_Z, 0}});
    input.keys.clear();

    const std::string pids = configuration.path + "/pids";
    const std::string file = configuration.path + "/test.desktop";
    std::ofstream(file) << "[Desktop Entry]\nName=Test Input Method\nExec=\"" << program << "\" \"" << pids << "\"\n";
    const auto replaceConfig = [&](std::string_view content) {
        const auto temporary = configuration.path + "/kwinrc.new";
        const auto target = configuration.path + "/kwinrc";
        CHECK(bool(std::ofstream(temporary) << content));
        CHECK(rename(temporary.c_str(), target.c_str()) == 0);
    };
    replaceConfig("[Wayland]\nInputMethod=" + file + "\n");

    client.wait([&] { return !log.commits.empty() && (version != "3" || log.applicationSerial == 1); });
    CHECK(log.commits == std::vector<std::string>{"composed"});
    CHECK(log.preedit == "xy" && log.cursor == 1 && log.before == 1 && log.after == 1);
    CHECK(version != "3" || log.applicationSerial == 1);
    type(KEY_A);
    type(KEY_C);
    type(KEY_B);
    client.wait([&] { return input.keys.size() >= 4; });
    client.answered();
    CHECK(input.keys == std::vector<std::pair<uint32_t, uint32_t>>{{KEY_A, 1}, {KEY_A, 0}, {KEY_B, 1}, {KEY_B, 0}});

    if (version == "3") {
        const auto covered = [&] { return world.screen.pixel(width / 2, height - 4) == blue; };
        int turns = 0;
        world.until([&] {
            CHECK(!covered());
            return ++turns == 40;
        });
        world.screen.input().touchDown(world.now, 3, 0.99f, 0.01f);
        world.screen.input().touchUp(world.now, 3);
        world.until(covered);
        type(KEY_LEFTSHIFT);
        turns = 0;
        world.until([&] {
            CHECK(covered());
            return ++turns == 40;
        });
        int sockets[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
        CHECK(world.engine.server().adopt(kdp::UniqueFd(sockets[0]), 1));
        kdp::Channel desk{kdp::UniqueFd(sockets[1])};
        kdp::connection::hello(desk, 1, 1, "virtual-keyboard-test");
        kdp::connection::get_seat(desk, 1, 2);
        kdp::connection::get_desk(desk, 1, 3);
        CHECK(desk.flush());
        world.until([&] {
            CHECK(desk.receive());
            while (auto message = desk.next()) {
                if (message->object() == 2 && message->opcode() == kdp::SeatEvent::virtual_keyboard_state) {
                    uint32_t mask = 0;
                    CHECK(message->read(mask) && message->done());
                    if ((mask & 7) == 7) {
                        return true;
                    }
                }
            }
            return false;
        });
        kdp::seat::show_virtual_keyboard(desk, 2, 0);
        CHECK(desk.flush());
        world.until([&] { return world.screen.pixel(width / 2, height - 4) == black; });
        kdp::seat::show_virtual_keyboard(desk, 2, 1);
        CHECK(desk.flush());
        world.until([&] { return world.screen.pixel(width / 2, height - 4) == blue; });
        pid_t first = 0;
        CHECK(std::ifstream(pids) >> first);
        CHECK(first > 0 && kill(first, SIGKILL) == 0);
        client.wait([&] { return log.commits.size() == 2; });
        pid_t again = 0;
        pid_t second = 0;
        CHECK(std::ifstream(pids) >> again >> second);
        CHECK(first == again && first != second && second > 0);
        const auto area = world.focused();
        world.engine.desktop().beginLock();
        world.engine.desktop().setGreeter(greeterNumber);
        client.wait([&] { return !input.focus; });
        world.click(area.x + 7, area.y + 7);
        client.wait([&] { return input.focus == window.surface; });
        zwp_text_input_v3_enable(three);
        zwp_text_input_v3_set_surrounding_text(three, "abc", 2, 2);
        zwp_text_input_v3_commit(three);
        client.answered();
        input.keys.clear();
        type(KEY_C);
        client.wait([&] { return input.keys.size() == 2; });
        CHECK(log.commits.size() == 2);
        CHECK(input.keys == std::vector<std::pair<uint32_t, uint32_t>>{{KEY_C, 1}, {KEY_C, 0}});
        replaceConfig("[Wayland]\n");
        world.until([&] { return kill(second, 0) < 0 && errno == ESRCH; });
        reported(0);
        input.keys.clear();
        type(KEY_C);
        client.wait([&] { return input.keys.size() == 2; });
        CHECK(input.keys == std::vector<std::pair<uint32_t, uint32_t>>{{KEY_C, 1}, {KEY_C, 0}});
    }
}
