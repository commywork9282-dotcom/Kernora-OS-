// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void interruptedClient(std::string_view stage, const char *ready)
{
    Client client;
    Window window(client);
    window.acknowledge = stage != "configure";
    Input input(client);
    Selections selections(client);
    window.configure(client);
    std::optional<Buffer> memory;
    std::optional<Buffer> extra;
    std::optional<Popup> popup;
    std::optional<Frame> callback;
    std::optional<Transfer> transfer;
    if (stage != "configure") {
        painted(client, window.surface, memory.emplace(client, 40, 32, redWord, stage != "shm"));
    }
    if (stage == "shm") {
        extra.emplace(client, 40, 32, blueWord).attach(window.surface);
        wl_surface_damage_buffer(window.surface, 0, 8, 40, 1);
    } else if (stage == "subsurface") {
        auto *child = client.surface();
        auto *nested = client.surface();
        client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
        client.keep(wl_subcompositor_get_subsurface(client.subcompositor, nested, child));
        extra.emplace(client, 6, 6, blueWord).commit(nested);
        wl_surface_commit(child);
    } else if (stage == "viewport") {
        auto *view = client.keep(wp_viewporter_get_viewport(client.viewporter, window.surface));
        client.keep(wp_fractional_scale_manager_v1_get_fractional_scale(client.fractional, window.surface));
        wp_viewport_set_destination(view, 20, 16);
        wl_surface_set_buffer_scale(window.surface, 2);
    } else if (stage == "popup") {
        auto &opened = popup.emplace(client, window, positioner(client));
        opened.window.configure(client);
        painted(client, opened.window.surface, extra.emplace(client, 12, 12, greenWord));
        xdg_popup_reposition(opened.proxy, positioner(client, 10, 12), 3);
    } else if (stage == "cursor") {
        client.wait([&] { return input.under == window.surface; });
        auto *cursor = client.surface();
        wl_pointer_set_cursor(input.pointer, input.enterSerial, cursor, 0, 0);
        painted(client, cursor, extra.emplace(client, 4, 4, blueWord));
    } else if (stage == "touch") {
        client.wait([&] { return input.capabilities & WL_SEAT_CAPABILITY_TOUCH; });
        input.bindTouch(client);
        CHECK(bool(std::ofstream(std::string(ready) + "-bound")));
        client.wait([&] { return input.downs == 1 && input.touchFrames == 1; });
    } else if (stage == "selection") {
        client.wait([&] { return input.focus == window.surface; });
        selections.offer(input.keySerial);
        client.wait([&] { return selections.clipboardOffer && selections.primaryOffer; });
        selections.receive(1, transfer.emplace());
        client.sync();
    } else if (stage == "frame") {
        xdg_toplevel_set_minimized(window.toplevel);
        client.wait([&] { return window.state(XDG_TOPLEVEL_STATE_SUSPENDED); });
        callback.emplace(client, window.surface);
        wl_surface_commit(window.surface);
    }
    client.sync();
    CHECK(!callback || callback->count == 0);
    CHECK(bool(std::ofstream(ready)));
    for (;;) {
        pause();
    }
}

void killedClient(bool stubborn, const char *ready)
{
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    if (stubborn) {
        std::signal(SIGTERM, SIG_IGN);
    }
    Client client;
    Window window(client);
    window.configure(client);
    Buffer memory(client, 40, 32, redWord);
    painted(client, window.surface, memory);
    CHECK(bool(std::ofstream(ready)));
    while (wl_display_dispatch(client.display) >= 0) { }
    _exit(43);
}

void killing(const char *self)
{
    using Clock = std::chrono::steady_clock;
    World world;
    {
        Client survivor(&world);
        Window window(survivor);
        window.configure(survivor);
        Buffer memory(survivor, 70, 56, greenWord);
        painted(survivor, window.surface, memory);
        const auto survivorId = world.engine.desktop().focused();
        for (const bool stubborn : {false, true}) {
            const auto ready = world.directory.path + (stubborn ? "/stubborn" : "/mild");
            const pid_t child = fork();
            CHECK(child >= 0);
            if (!child) {
                execl(self, self, "killed-client", stubborn ? "stubborn" : "mild", ready.c_str(), static_cast<const char *>(nullptr));
                _exit(127);
            }
            world.until([&] { return std::filesystem::exists(ready); }, true, 3000ms);
            const auto victim = world.engine.desktop().focused();
            CHECK(victim != survivorId);
            const auto asked = Clock::now();
            world.engine.desktop().kill(victim);
            int status = 0;
            world.until([&] { return waitpid(child, &status, WNOHANG) == child; }, true, 8000ms);
            const auto took = Clock::now() - asked;
            if (stubborn) {
                CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 43 && took > 4500ms);
            } else {
                CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM && took < 2000ms);
            }
            world.clean(2);
            CHECK(!world.engine.desktop().place(victim));
            CHECK(world.engine.desktop().focused() == survivorId);
        }
        painted(survivor, window.surface, memory);
    }
    world.clean();
}

void interruptions(const char *self)
{
    World world;
    {
        Client survivor(&world);
        Window window(survivor);
        Input input(survivor);
        Selections selections(survivor);
        window.configure(survivor);
        Buffer memory(survivor, 70, 56, greenWord);
        painted(survivor, window.surface, memory);
        const auto survivorId = world.engine.desktop().focused();
        for (const char *stage : {"configure", "shm", "subsurface", "viewport", "popup", "cursor", "touch", "selection", "frame"}) {
            const auto ready = world.directory.path + '/' + stage;
            const pid_t child = fork();
            CHECK(child >= 0);
            if (!child) {
                execl(self, self, "interrupted-client", stage, ready.c_str(), static_cast<const char *>(nullptr));
                _exit(127);
            }
            ++world.connections;
            bool touchEnabled = false;
            bool touchSent = false;
            world.until([&] {
                int status = 0;
                CHECK(waitpid(child, &status, WNOHANG) == 0);
                if (std::string_view(stage) == "cursor" && world.engine.desktop().focused() != survivorId) {
                    world.aim(width / 2, height / 2);
                }
                if (stage == std::string_view("touch") && world.engine.desktop().focused() != survivorId) {
                    if (!touchEnabled) {
                        world.screen.input().touchDown(world.now, 7, 0, 0);
                        world.screen.input().touchUp(world.now, 7);
                        touchEnabled = true;
                    }
                    if (!touchSent && std::filesystem::exists(ready + "-bound")) {
                        world.screen.input().touchDown(world.now, 7, 0.5f, 0.5f);
                        touchSent = true;
                    }
                }
                return std::filesystem::exists(ready);
            }, true, 2000ms);
            const auto interrupted = world.engine.desktop().focused();
            std::vector<std::weak_ptr<kengine::Buffer>> attached;
            {
                const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1}, world.now);
                for (const auto &item : frame.items) {
                    if (item.buffer && item.layer >> 32 == world.connections) {
                        attached.emplace_back(item.buffer);
                    }
                }
            }
            if (std::string_view(stage) != "configure" && std::string_view(stage) != "frame" && std::string_view(stage) != "cursor") {
                CHECK(!attached.empty());
            }
            CHECK(kill(child, SIGKILL) == 0);
            int status = 0;
            CHECK(waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
            world.clean(2);
            CHECK(std::ranges::all_of(attached, [](const auto &attachment) { return attachment.expired(); }));
            if (interrupted != survivorId) {
                CHECK(!world.engine.desktop().place(interrupted));
            }
            for (kengine::LayerId layer = 2; layer < 32; ++layer) {
                CHECK(!world.engine.desktop().scene().exists((world.connections << 32) | layer));
            }
            painted(survivor, window.surface, memory);
            CHECK(world.engine.desktop().focused() == survivorId);
            if (touchSent) {
                survivor.wait([&] { return input.capabilities & WL_SEAT_CAPABILITY_TOUCH; });
                input.bindTouch(survivor);
                world.screen.input().touchUp(world.now, 7);
                world.screen.input().touchDown(world.now, 7, 0.5f, 0.5f);
                world.screen.input().touchUp(world.now, 7);
                survivor.wait([&] { return input.downs == 1 && input.ups == 1; });
                CHECK(input.touched == window.surface);
            }
            CHECK(!selections.clipboardOffer && !selections.primaryOffer);
            world.aim(4, 4);
        }
    }
    world.clean();
}

void randomRequests()
{
    constexpr size_t sessions = 24;
    constexpr size_t requests = 48;
    std::mt19937 random(20261221);
    World world;
    const auto end = std::chrono::steady_clock::now() + 7s;
    for (size_t session = 0; session < sessions; ++session) {
        {
            Client client(&world);
            Window window(client);
            window.configure(client);
            Buffer first(client, 22, 18, redWord);
            Buffer second(client, 22, 18, greenWord);
            auto *child = client.surface();
            auto *role = client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
            painted(client, window.surface, first);
            auto *region = client.keep(wl_compositor_create_region(client.compositor));
            auto *view = client.keep(wp_viewporter_get_viewport(client.viewporter, child));
            for (size_t request = 0; request < requests; ++request) {
                const int32_t offset = static_cast<int32_t>(random() % 32);
                switch (random() % 12) {
                case 0:
                    wl_subsurface_set_position(role, offset, -offset);
                    break;
                case 1:
                    wl_subsurface_place_above(role, window.surface);
                    break;
                case 2:
                    wl_subsurface_place_below(role, window.surface);
                    break;
                case 3:
                    wl_subsurface_set_sync(role);
                    break;
                case 4:
                    wl_subsurface_set_desync(role);
                    break;
                case 5:
                    second.commit(child);
                    break;
                case 6:
                    wl_surface_attach(child, nullptr, 0, 0);
                    wl_surface_commit(child);
                    break;
                case 7:
                    wl_region_add(region, offset, -offset, 8, 8);
                    wl_surface_set_input_region(child, region);
                    break;
                case 8:
                    wl_region_subtract(region, -offset, offset, 5, 12);
                    wl_surface_set_input_region(child, region);
                    break;
                case 9:
                    wl_surface_damage_buffer(child, offset, -offset, 3, 4);
                    break;
                case 10:
                    wp_viewport_set_destination(view, offset + 1, 12);
                    break;
                case 11:
                    wl_surface_commit(window.surface);
                    break;
                }
            }
            Frame frame(client, window.surface);
            wl_surface_commit(window.surface);
            frame.wait(client);
            CHECK(std::chrono::steady_clock::now() < end);
            if (session % 3 == 0) {
                wl_surface_set_buffer_scale(child, 0);
                world.until([&] { return client.dispatch() < 0; });
                CHECK(wl_display_get_error(client.display) == EPROTO);
            }
        }
        world.clean();
    }
}
