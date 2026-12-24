// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void contentTypeTest()
{
    World world;
    {
        Client client(&world);
        auto *manager = global<wp_content_type_manager_v1>(client, wp_content_type_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        wp_content_type_v1_set_content_type(orphan, WP_CONTENT_TYPE_V1_TYPE_PHOTO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *second = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        CHECK(second);
        world.until([&] { return client.dispatch() < 0; });
        const wl_interface *interface = nullptr;
        const uint32_t code = wl_display_get_protocol_error(client.display, &interface, nullptr);
        CHECK(code == WP_CONTENT_TYPE_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED);
        CHECK(interface == &wp_content_type_manager_v1_interface);
    }
    world.clean();
    {
        Client client(&world);
        auto *manager = global<wp_content_type_manager_v1>(client, wp_content_type_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        client.forget(surface);
        wl_surface_destroy(surface);
        client.sync();
        CHECK(client.dispatch() >= 0);
        wp_content_type_v1_set_content_type(orphan, WP_CONTENT_TYPE_V1_TYPE_VIDEO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *fresh = client.surface();
        auto *firstObject = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, fresh));
        wp_content_type_v1_set_content_type(firstObject, WP_CONTENT_TYPE_V1_TYPE_PHOTO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(firstObject);
        wp_content_type_v1_destroy(firstObject);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *replacement = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, fresh));
        wp_content_type_v1_set_content_type(replacement, WP_CONTENT_TYPE_V1_TYPE_NONE);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(fresh);
        wl_surface_destroy(fresh);
        client.sync();
    }
    world.clean();
}

struct KeyWatch {
    explicit KeyWatch(org_kde_kwin_keystate *watched)
        : watch(watched)
    {
        static const org_kde_kwin_keystate_listener listener{[](void *data, org_kde_kwin_keystate *, uint32_t key, uint32_t state) {
            static_cast<KeyWatch *>(data)->states[key] = state;
        }};
        org_kde_kwin_keystate_add_listener(watch, &listener, this);
    }
    bool is(uint32_t key, uint32_t state) const
    {
        return states.contains(key) && states.at(key) == state;
    }

    org_kde_kwin_keystate *watch;
    std::map<uint32_t, uint32_t> states;
};

struct Allowed {
    explicit Allowed(std::string_view interfaces)
    {
        CHECK(std::filesystem::create_directories(folder.path + "/applications"));
        write("org.kernora.test", "Exec=" + std::filesystem::read_symlink("/proc/self/exe").string() + "\nX-KDE-Wayland-Interfaces=" + std::string(interfaces) + "\n");
        CHECK(setenv("XDG_DATA_DIRS", folder.path.c_str(), 1) == 0);
        CHECK(setenv("XDG_DATA_HOME", folder.path.c_str(), 1) == 0);
    }
    void write(const std::string &app, const std::string &lines) const
    {
        CHECK(bool(std::ofstream(folder.path + "/applications/" + app + ".desktop") << "[Desktop Entry]\nName=Test\n" << lines));
    }
    Directory folder;
};

bool offered(Client &client, const wl_interface &interface)
{
    struct Search {
        const wl_interface &interface;
        bool found = false;
    } search{interface};
    auto *registry = wl_display_get_registry(client.display);
    static const wl_registry_listener listener{
        [](void *data, wl_registry *, uint32_t, const char *type, uint32_t) {
            auto &wanted = *static_cast<Search *>(data);
            wanted.found |= std::string_view(type) == wanted.interface.name;
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registry, &listener, &search);
    client.sync();
    wl_registry_destroy(registry);
    return search.found;
}

void keyStatesTest()
{
    {
        World world;
        Client stranger(&world);
        CHECK(!offered(stranger, org_kde_kwin_keystate_interface));
    }
    const Allowed allowed("org_kde_kwin_keystate");
    World world;
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer base(client, 70, 56, redWord);
    painted(client, window.surface, base);
    Input input(client);
    client.wait([&] { return input.focus == window.surface; });
    Client other(&world);
    KeyWatch now(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface));
    KeyWatch before(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface, {}, 4));
    other.sync();
    CHECK(now.states.empty() && before.states.empty());
    org_kde_kwin_keystate_fetchStates(now.watch);
    org_kde_kwin_keystate_fetchStates(before.watch);
    other.sync();
    CHECK(now.states == (std::map<uint32_t, uint32_t>{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}}));
    CHECK(before.states == (std::map<uint32_t, uint32_t>{{0, 0}, {1, 0}, {2, 0}}));

    const auto key = [&](uint32_t code, bool pressed) {
        world.screen.input().keyChanged(world.now, code, pressed);
    };
    key(KEY_CAPSLOCK, true);
    key(KEY_CAPSLOCK, false);
    other.wait([&] { return now.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED); });
    other.wait([&] { return before.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED); });
    KeyWatch late(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface));
    org_kde_kwin_keystate_fetchStates(late.watch);
    other.sync();
    CHECK(late.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED));

    for (const auto &[code, shown] : std::initializer_list<std::pair<uint32_t, uint32_t>>{{KEY_LEFTSHIFT, ORG_KDE_KWIN_KEYSTATE_KEY_SHIFT},
                                                                                          {KEY_LEFTCTRL, ORG_KDE_KWIN_KEYSTATE_KEY_CONTROL},
                                                                                          {KEY_LEFTALT, ORG_KDE_KWIN_KEYSTATE_KEY_ALT},
                                                                                          {KEY_LEFTMETA, ORG_KDE_KWIN_KEYSTATE_KEY_META}}) {
        key(code, true);
        other.wait([&] { return now.is(shown, ORG_KDE_KWIN_KEYSTATE_STATE_PRESSED); });
        key(code, false);
        other.wait([&] { return now.is(shown, ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED); });
    }
    CHECK(before.states == (std::map<uint32_t, uint32_t>{{0, 2}, {1, 0}, {2, 0}}));

    other.forget(now.watch);
    org_kde_kwin_keystate_destroy(now.watch);
    other.sync();
    now.states.clear();
    key(KEY_CAPSLOCK, true);
    key(KEY_CAPSLOCK, false);
    other.wait([&] { return before.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED); });
    CHECK(now.states.empty());
}

struct Feedback {
    struct Launch {
        std::string app;
        bool finished = false;
    };
    explicit Feedback(Client &listener)
        : client(listener)
    {
        static const org_kde_plasma_activation_listener one{
            [](void *data, org_kde_plasma_activation *, const char *app) { static_cast<Launch *>(data)->app = app; },
            [](void *data, org_kde_plasma_activation *) { static_cast<Launch *>(data)->finished = true; },
        };
        static const org_kde_plasma_activation_feedback_listener all{[](void *data, org_kde_plasma_activation_feedback *, org_kde_plasma_activation *launch) {
            auto &feedback = *static_cast<Feedback *>(data);
            feedback.client.keep(launch);
            org_kde_plasma_activation_add_listener(launch, &one, &feedback.launches.emplace_back());
            feedback.objects.push_back(launch);
        }};
        org_kde_plasma_activation_feedback_add_listener(global<org_kde_plasma_activation_feedback>(client, org_kde_plasma_activation_feedback_interface), &all, this);
        client.sync();
    }

    Client &client;
    std::deque<Launch> launches;
    std::vector<org_kde_plasma_activation *> objects;
};

struct TaskRow {
    explicit TaskRow(Client &listener)
        : client(listener)
    {
        static const org_kde_plasma_window_management_listener list{
            .show_desktop_changed = [](void *, org_kde_plasma_window_management *, uint32_t) {},
            .window = [](void *, org_kde_plasma_window_management *, uint32_t) {},
            .stacking_order_changed = [](void *, org_kde_plasma_window_management *, wl_array *) {},
            .stacking_order_uuid_changed = [](void *, org_kde_plasma_window_management *, const char *) {},
            .window_with_uuid = [](void *data, org_kde_plasma_window_management *, uint32_t, const char *uuid) { static_cast<TaskRow *>(data)->add(uuid); },
            .stacking_order_changed_2 = [](void *, org_kde_plasma_window_management *) {},
        };
        manager = global<org_kde_plasma_window_management>(client, org_kde_plasma_window_management_interface);
        org_kde_plasma_window_management_add_listener(manager, &list, this);
        client.sync();
    }
    void add(const char *uuid)
    {
        static const org_kde_plasma_window_listener events{
            .title_changed = [](void *data, org_kde_plasma_window *, const char *title) { static_cast<TaskRow *>(data)->titles.emplace_back(title); },
            .app_id_changed = [](void *, org_kde_plasma_window *, const char *) {},
            .state_changed = [](void *, org_kde_plasma_window *, uint32_t) {},
            .virtual_desktop_changed = [](void *, org_kde_plasma_window *, int32_t) {},
            .themed_icon_name_changed = [](void *data, org_kde_plasma_window *, const char *name) { static_cast<TaskRow *>(data)->names.emplace_back(name); },
            .unmapped = [](void *, org_kde_plasma_window *) {},
            .initial_state = [](void *data, org_kde_plasma_window *) { static_cast<TaskRow *>(data)->ready = true; },
            .parent_window = [](void *, org_kde_plasma_window *, org_kde_plasma_window *) {},
            .geometry = [](void *, org_kde_plasma_window *, int32_t, int32_t, uint32_t, uint32_t) {},
            .icon_changed = [](void *data, org_kde_plasma_window *) { ++static_cast<TaskRow *>(data)->pictures; },
            .pid_changed = [](void *, org_kde_plasma_window *, uint32_t) {},
            .virtual_desktop_entered = [](void *, org_kde_plasma_window *, const char *) {},
            .virtual_desktop_left = [](void *, org_kde_plasma_window *, const char *) {},
            .application_menu = [](void *, org_kde_plasma_window *, const char *, const char *) {},
            .activity_entered = [](void *, org_kde_plasma_window *, const char *) {},
            .activity_left = [](void *, org_kde_plasma_window *, const char *) {},
            .resource_name_changed = [](void *, org_kde_plasma_window *, const char *) {},
            .client_geometry = [](void *, org_kde_plasma_window *, int32_t, int32_t, uint32_t, uint32_t) {},
        };
        row = client.keep(org_kde_plasma_window_management_get_window_by_uuid(manager, uuid));
        org_kde_plasma_window_add_listener(row, &events, this);
    }
    kdp::UniqueFd ask()
    {
        int ends[2];
        CHECK(pipe2(ends, O_CLOEXEC | O_NONBLOCK) == 0);
        const kdp::UniqueFd to(ends[1]);
        org_kde_plasma_window_get_icon(row, to.get());
        client.sync();
        return kdp::UniqueFd(ends[0]);
    }
    std::vector<std::byte> read(const kdp::UniqueFd &from)
    {
        std::vector<std::byte> all;
        ssize_t got = -1;
        while (got) {
            std::array<std::byte, 65536> part;
            client.wait([&] {
                got = ::read(from.get(), part.data(), part.size());
                return got >= 0;
            });
            all.insert(all.end(), part.begin(), part.begin() + got);
        }
        return all;
    }

    Client &client;
    org_kde_plasma_window_management *manager = nullptr;
    org_kde_plasma_window *row = nullptr;
    std::vector<std::string> names;
    std::vector<std::string> titles;
    int pictures = 0;
    bool ready = false;
};

void taskIconsTest()
{
    std::signal(SIGPIPE, SIG_IGN);
    const Allowed allowed("org_kde_plasma_window_management");
    allowed.write("org.kernora.IconTest", "Icon=guess\n");
    World world(false, "default", {}, 1.0f, bridge::shellRole);
    Client panel(&world);
    TaskRow row(panel);
    Client program(&world);
    Window window(program);
    xdg_toplevel_set_app_id(window.toplevel, "org.kernora.IconTest");
    window.configure(program);
    Buffer picture(program, 42, 34, blueWord);
    picture.commit(window.surface);
    program.sync();
    panel.wait([&] { return row.ready; });
    CHECK(row.names == std::vector<std::string>{"guess"} && row.pictures == 0);
    CHECK(row.read(row.ask()) == bridge::packedIcon({}));

    auto &desktop = world.engine.desktop();
    const auto id = desktop.focused();
    desktop.setIcon(id, {"chosen", nullptr}, kengine::IconUse::Task);
    panel.wait([&] { return row.names.size() == 2; });
    CHECK(row.names.back() == "chosen" && row.pictures == 0);

    const std::vector<kengine::PictureSize> sizes{{256, 200, 1}, {3, 2, 1}};
    std::vector<uint32_t> points(256 * 200 + 6);
    for (uint32_t at = 0; at < points.size(); ++at) {
        points[at] = 0xff000000 | at * 2654435761u >> 8;
    }
    const auto send = [&] {
        desktop.setIcon(id, {}, kengine::IconUse::Task);
        desktop.setPictures(id, kengine::picturesFrom(bridge::sealedMemory(std::as_bytes(std::span(points))), std::as_bytes(std::span(sizes))), kengine::IconUse::Task);
    };
    send();
    panel.wait([&] { return row.pictures == 1; });
    CHECK(row.names.back().empty());
    const kdp::UniqueFd lazy = row.ask();
    std::vector<kdp::UniqueFd> stuck;
    for (int count = 0; count < 100; ++count) {
        stuck.push_back(row.ask());
    }
    bridge::Pictures own{bridge::sealedMemory(std::as_bytes(std::span(points))), {{256, 200, 1}, {3, 2, 1}}};
    const auto wanted = bridge::packedIcon(own);
    CHECK(wanted.size() > points.size() * 4 && row.read(lazy) == wanted);
    CHECK(row.read(stuck.back()).empty());
    stuck.clear();
    desktop.setIcon(id, {"again", nullptr}, kengine::IconUse::Task);
    panel.wait([&] { return row.names.back() == "again"; });
    CHECK(row.pictures == 1);
    CHECK(row.read(row.ask()) == bridge::packedIcon({}));
}

struct Prompt {
    Prompt()
    {
        CHECK(bool(std::ofstream(path) << "#!/bin/sh\ntrap 'echo > \"$0.end\"; exit 0' TERM\n"
                                          "{ printf '%s\\n' \"$@\"; echo \"$WAYLAND_DISPLAY $DISPLAY $XDG_ACTIVATION_TOKEN\"; } > \"$0.new\"\n"
                                          "mv \"$0.new\" \"$0.asked\"\nwhile :; do sleep 0.02; done\n"));
        std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    }
    bool took(const char *what) const
    {
        return std::filesystem::remove(path + what);
    }
    std::vector<std::string> words() const
    {
        std::ifstream file(path + ".asked");
        std::vector<std::string> all;
        for (std::string line; std::getline(file, line);) {
            all.push_back(line);
        }
        return all;
    }
    Directory folder;
    std::string path = folder.path + "/prompt";
};

void patienceTest()
{
    struct States final : kengine::DeskWatcher {
        void windowChanged(kengine::WindowId id, const kengine::WindowInfo *, const kengine::WindowInfo &info) override { windows.insert_or_assign(id, info); }
        void windowClosed(kengine::WindowId id) override { windows.erase(id); }
        void stackChanged(const std::vector<kengine::WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const kengine::Rect &) override {}
        void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
        std::map<kengine::WindowId, kengine::WindowInfo> windows;
    } states;
    const Allowed allowed("org_kde_plasma_window_management");
    const Prompt prompt;
    World world(false, "default", {}, 1.0f, bridge::shellRole, false, {240ms, prompt.path});
    auto &desktop = world.engine.desktop();
    desktop.watch(states);
    Client panel(&world);
    TaskRow row(panel);
    Client program(&world);
    program.answers = false;
    auto window = std::make_unique<Window>(program);
    xdg_toplevel_set_title(window->toplevel, "  Slow\n\tprogram ");
    xdg_toplevel_set_app_id(window->toplevel, "org.kernora.Slow");
    window->configure(program);
    Buffer picture(program, 42, 34, blueWord);
    picture.commit(window->surface);
    program.wait([&] { return !program.pings.empty(); });
    const auto id = desktop.focused();
    const auto silent = [&] { return bool(states.windows.at(id).states & kengine::NotResponding); };
    panel.wait([&] { return row.ready; });
    CHECK(!silent() && row.titles == std::vector<std::string>{"Slow program"} && program.pings.size() == 1);
    program.wait(silent);
    std::this_thread::sleep_for(200ms);
    program.sync();
    CHECK(silent() && !prompt.took(".asked"));

    desktop.setTaskTitle(id, "Slow program (waiting)");
    panel.wait([&] { return row.titles.back() == "Slow program (waiting)"; });
    xdg_toplevel_set_title(window->toplevel, "Other");
    program.sync();
    panel.sync();
    CHECK(row.titles.size() == 2);
    xdg_wm_base_pong(program.shell, program.pings.front());
    program.wait([&] { return !silent(); });
    desktop.setTaskTitle(id, "");
    panel.wait([&] { return row.titles.back() == "Other"; });

    desktop.askToClose(id);
    program.wait([&] { return program.pings.size() == 2; });
    xdg_wm_base_pong(program.shell, 12345);
    program.wait([&] { return std::filesystem::exists(prompt.path + ".asked"); });
    CHECK(silent());
    const auto words = prompt.words();
    CHECK(words.size() == 15);
    CHECK(words[0] == "-platform" && words[1] == "wayland" && words[2] == "--pid" && words[3] == std::to_string(getpid()));
    CHECK(words[4] == "--windowname" && words[5] == "Other" && words[6] == "--applicationname" && words[7] == "org.kernora.Slow");
    CHECK(words[8] == "--wid" && words[9].size() == 32 && words[10] == "--hostname" && words[11] == "localhost" && words[12] == "--timestamp" && words[13].empty());
    CHECK(words[14].starts_with("wayland-test " + world.xDisplay + " ") && words[14].size() > 16 + world.xDisplay.size());
    {
        auto *importer = global<zxdg_importer_v2>(panel, zxdg_importer_v2_interface);
        auto *known = panel.keep(zxdg_importer_v2_import_toplevel(importer, words[9].c_str()));
        bool lost = false;
        static const zxdg_imported_v2_listener listener{[](void *data, zxdg_imported_v2 *) { *static_cast<bool *>(data) = true; }};
        zxdg_imported_v2_add_listener(known, &listener, &lost);
        panel.sync();
        CHECK(!lost);
        panel.forget(known);
        zxdg_imported_v2_destroy(known);
    }
    CHECK(prompt.took(".asked"));
    desktop.askToClose(id);
    program.wait([&] { return program.pings.size() == 3; });
    std::this_thread::sleep_for(300ms);
    program.sync();
    CHECK(!prompt.took(".asked") && !prompt.took(".end"));
    xdg_wm_base_pong(program.shell, program.pings.back());
    program.wait([&] { return !silent() && std::filesystem::exists(prompt.path + ".end"); });
    CHECK(prompt.took(".end"));

    desktop.askToClose(id);
    program.wait([&] { return std::filesystem::exists(prompt.path + ".asked"); });
    wl_surface_attach(window->surface, nullptr, 0, 0);
    wl_surface_commit(window->surface);
    program.wait([&] { return !states.windows.contains(id); });
    program.sync();
}

void launchesTest()
{
    {
        World world;
        Client stranger(&world);
        CHECK(!offered(stranger, org_kde_plasma_activation_feedback_interface));
    }
    const Allowed allowed("org_kde_plasma_window_management,org_kde_plasma_activation_feedback");
    allowed.write("org.kernora.ActivationTest", "Icon=x\n");
    World world(false, "default", {}, 1.0f, bridge::shellRole);
    Client panel(&world);
    Feedback feedback(panel);
    const auto start = [&] {
        activationToken(panel, panel.surface(), 0);
        world.turn();
        panel.sync();
    };
    start();
    CHECK(feedback.launches.size() == 1 && feedback.launches[0].app == "org.kernora.ActivationTest" && !feedback.launches[0].finished);
    start();
    CHECK(feedback.launches.size() == 2 && feedback.launches[0].finished && !feedback.launches[1].finished);
    panel.forget(feedback.objects[1]);
    org_kde_plasma_activation_destroy(feedback.objects[1]);
    panel.sync();
    start();
    CHECK(feedback.launches.size() == 3 && !feedback.launches[1].finished && !feedback.launches[2].finished);

    Client program(&world);
    Input input(program);
    Window window(program);
    xdg_toplevel_set_app_id(window.toplevel, "org.kernora.ActivationTest");
    window.configure(program);
    Buffer picture(program, 42, 34, blueWord);
    picture.commit(window.surface);
    program.wait([&] { return input.focus == window.surface; });
    panel.wait([&] { return feedback.launches[2].finished; });
    start();
    CHECK(feedback.launches.size() == 3);

    Window other(program);
    other.configure(program);
    Buffer second(program, 31, 27, redWord);
    second.commit(other.surface);
    program.wait([&] { return input.focus == other.surface; });
    start();
    CHECK(feedback.launches.size() == 4);
    allowed.write("org.kernora.ActivationTest", "StartupNotify=false\n");
    start();
    CHECK(feedback.launches.size() == 4 && feedback.launches[3].finished);
}

void alphaTest()
{
    World world;
    {
        Client client(&world);
        Window window(client);
        window.configure(client);
        Buffer picture(client, 24, 16, redWord);
        painted(client, window.surface, picture);
        const auto area = world.focused();
        const int x = static_cast<int>(area.x) + 4;
        const int y = static_cast<int>(area.y) + 4;
        const auto commit = [&] {
            Frame shown(client, window.surface);
            wl_surface_commit(window.surface);
            shown.wait(client);
        };
        pixel(world, x, y, red);
        auto *manager = global<wp_alpha_modifier_v1>(client, wp_alpha_modifier_v1_interface);
        auto *object = client.keep(wp_alpha_modifier_v1_get_surface(manager, window.surface));
        wp_alpha_modifier_surface_v1_set_multiplier(object, 0x80000000u);
        client.sync();
        world.turn();
        CHECK(world.screen.pixel(x, y) == red);
        commit();
        world.until([&] {
            const auto mixed = world.screen.pixel(x, y);
            return std::abs(mixed[0] - red[0] / 2) <= 2 && mixed[1] == red[1] && mixed[2] == red[2] && mixed[3] == 255;
        });
        client.forget(object);
        wp_alpha_modifier_surface_v1_destroy(object);
        client.sync();
        world.turn();
        CHECK(world.screen.pixel(x, y) != red);
        commit();
        world.until([&] { return world.screen.pixel(x, y) == red; });
        object = client.keep(wp_alpha_modifier_v1_get_surface(manager, window.surface));
        client.sync();
        CHECK(object && client.dispatch() >= 0);
    }
    world.clean();
    const auto refused = [&](uint32_t code, const wl_interface &source, auto act) {
        {
            Client client(&world);
            auto *manager = global<wp_alpha_modifier_v1>(client, wp_alpha_modifier_v1_interface);
            wl_surface *surface = client.surface();
            act(client, manager, surface, client.keep(wp_alpha_modifier_v1_get_surface(manager, surface)));
            world.until([&] { return client.dispatch() < 0; });
            const wl_interface *interface = nullptr;
            CHECK(wl_display_get_protocol_error(client.display, &interface, nullptr) == code && interface == &source);
        }
        world.clean();
    };
    refused(WP_ALPHA_MODIFIER_V1_ERROR_ALREADY_CONSTRUCTED, wp_alpha_modifier_v1_interface, [](Client &client, auto *manager, wl_surface *surface, auto *) {
        client.keep(wp_alpha_modifier_v1_get_surface(manager, surface));
    });
    refused(WP_ALPHA_MODIFIER_SURFACE_V1_ERROR_NO_SURFACE, wp_alpha_modifier_surface_v1_interface, [](Client &client, auto *, wl_surface *surface, auto *object) {
        client.forget(surface);
        wl_surface_destroy(surface);
        wp_alpha_modifier_surface_v1_set_multiplier(object, 1);
    });
}

void tearingTest()
{
    World world;
    {
        Client client(&world);
        auto *manager = global<wp_tearing_control_manager_v1>(client, wp_tearing_control_manager_v1_interface);
        auto *surface = client.surface();
        auto *object = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        wp_tearing_control_v1_set_presentation_hint(object, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *again = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        CHECK(again);
        world.until([&] { return client.dispatch() < 0; });
        const wl_interface *interface = nullptr;
        const uint32_t code = wl_display_get_protocol_error(client.display, &interface, nullptr);
        CHECK(code == WP_TEARING_CONTROL_MANAGER_V1_ERROR_TEARING_CONTROL_EXISTS);
        CHECK(interface == &wp_tearing_control_manager_v1_interface);
    }
    world.clean();
    {
        Client client(&world);
        auto *manager = global<wp_tearing_control_manager_v1>(client, wp_tearing_control_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        client.forget(surface);
        wl_surface_destroy(surface);
        client.sync();
        CHECK(client.dispatch() >= 0);
        wp_tearing_control_v1_set_presentation_hint(orphan, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_VSYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *fresh = client.surface();
        auto *firstObject = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, fresh));
        wp_tearing_control_v1_set_presentation_hint(firstObject, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(firstObject);
        wp_tearing_control_v1_destroy(firstObject);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *replacement = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, fresh));
        wp_tearing_control_v1_set_presentation_hint(replacement, 0xffffffffu);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(fresh);
        wl_surface_destroy(fresh);
        client.sync();
    }
    world.clean();
}
