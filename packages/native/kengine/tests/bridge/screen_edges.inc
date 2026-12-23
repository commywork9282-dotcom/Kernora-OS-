// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void screenEdges()
{
    World world;
    auto &desktop = world.engine.desktop();
    {
        Client client(&world);
        CHECK(client.layers && client.screenEdges);
        CHECK(kde_screen_edge_manager_v1_get_version(client.screenEdges) == 1);
        Input input(client);
        auto *surface = client.surface();
        auto *panel = client.keep(zwlr_layer_shell_v1_get_layer_surface(client.layers, surface, nullptr, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "dock"));
        int configured = 0;
        static const zwlr_layer_surface_v1_listener listener{
            .configure = [](void *data, zwlr_layer_surface_v1 *layer, uint32_t serial, uint32_t w, uint32_t h) {
                CHECK(w == 80 && h == 20);
                zwlr_layer_surface_v1_ack_configure(layer, serial);
                ++*static_cast<int *>(data);
            },
            .closed = [](void *, auto *) { CHECK(false); },
        };
        zwlr_layer_surface_v1_add_listener(panel, &listener, &configured);
        zwlr_layer_surface_v1_set_anchor(panel, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP);
        zwlr_layer_surface_v1_set_size(panel, 80, 20);
        wl_surface_commit(surface);
        client.wait([&] { return configured == 1; });
        Buffer bar(client, 80, 20, redWord);
        painted(client, surface, bar);
        const auto seen = [&](const Pixel &colour) {
            client.wait([&] { return world.screen.pixel(90, 10) == colour; });
        };
        seen(red);
        world.aim(70, 10);
        client.wait([&] { return input.under == surface; });
        auto *edge = client.keep(kde_screen_edge_manager_v1_get_auto_hide_screen_edge(client.screenEdges, KDE_SCREEN_EDGE_MANAGER_V1_BORDER_TOP, surface));
        const auto arm = [&] {
            kde_auto_hide_screen_edge_v1_activate(edge);
            seen(black);
        };
        arm();
        client.wait([&] { return !input.under; });
        world.click(70, 10);
        client.sync();
        CHECK(input.buttons.empty());

        const auto hit = [&](kengine::Nanoseconds when, float x) {
            world.now = std::max(world.now, when);
            world.screen.input().pointerPlaced(when, x / width, 0);
        };
        auto time = world.now;
        hit(time, 10);
        hit(time + 100000000, 10);
        CHECK(desktop.pointer().y == 0);
        hit(time + 200000000, 45);
        CHECK(desktop.pointer().y == 1);
        hit(time + 274000000, 45);
        CHECK(desktop.pointer().y == 1);
        world.turn();
        pixel(world, 90, 10, black);
        hit(time + 275000000, 45);
        seen(red);

        arm();
        hit(time + 300000000, 45);
        CHECK(desktop.pointer().y == 0);
        pixel(world, 90, 10, black);
        const auto swipe = [&](int32_t finger, float end) {
            auto &seat = world.screen.input();
            seat.touchDown(world.now, finger, 0.5f, 0);
            seat.touchMoved(world.now, finger, 0.5f, end / height);
            seat.touchUp(world.now, finger);
        };
        swipe(1, 20);
        world.turn();
        pixel(world, 90, 10, black);
        swipe(2, 50);
        seen(red);

        arm();
        CHECK(desktop.watchLock([](uint32_t) {}));
        desktop.beginLock();
        hit(time += 1000000000, 45);
        hit(time + 100000000, 45);
        swipe(3, 60);
        desktop.endLock();
        world.aim(70, 10);
        client.sync();
        CHECK(!input.under);
        kde_auto_hide_screen_edge_v1_deactivate(edge);
        seen(red);

        arm();
        {
            Client fullClient(&world);
            Window full(fullClient);
            xdg_toplevel_set_fullscreen(full.toplevel, nullptr);
            full.configure(fullClient);
            CHECK(full.state(XDG_TOPLEVEL_STATE_FULLSCREEN));
            Buffer body(fullClient, width, height, blueWord);
            painted(fullClient, full.surface, body);
            seen(blue);
            hit(time += 1000000000, 45);
            hit(time + 100000000, 45);
            swipe(4, 60);
        }
        world.clean(2);
        seen(black);
        client.forget(edge);
        kde_auto_hide_screen_edge_v1_destroy(edge);
        seen(red);
        CHECK(configured == 1);

        reject(world, kde_screen_edge_manager_v1_interface, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_INVALID_BORDER, [](ErrorCase &test) {
            auto *target = test.client.surface();
            test.client.keep(kde_screen_edge_manager_v1_get_auto_hide_screen_edge(test.client.screenEdges, 0, target));
        });
        reject(world, kde_screen_edge_manager_v1_interface, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_INVALID_ROLE, [](ErrorCase &test) {
            auto *target = test.toplevel().surface;
            test.client.keep(kde_screen_edge_manager_v1_get_auto_hide_screen_edge(test.client.screenEdges, KDE_SCREEN_EDGE_MANAGER_V1_BORDER_TOP, target));
        });
        reject(world, kde_screen_edge_manager_v1_interface, KDE_SCREEN_EDGE_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED, [](ErrorCase &test) {
            auto *target = test.client.surface();
            test.client.keep(zwlr_layer_shell_v1_get_layer_surface(test.client.layers, target, nullptr, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "dock"));
            for (int i = 0; i < 2; ++i) {
                test.client.keep(kde_screen_edge_manager_v1_get_auto_hide_screen_edge(test.client.screenEdges, KDE_SCREEN_EDGE_MANAGER_V1_BORDER_TOP, target));
            }
        });
    }
    world.clean();
}
