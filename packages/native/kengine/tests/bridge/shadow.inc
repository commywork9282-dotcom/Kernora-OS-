// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void shadows()
{
    World world;
    Client client(&world);
    Window window(client);
    Input input(client);
    window.configure(client);
    Buffer base(client, 60, 48, redWord);
    painted(client, window.surface, base);
    const auto area = world.focused();
    const auto x = static_cast<int>(area.x);
    const auto y = static_cast<int>(area.y);
    const auto manager = global<org_kde_kwin_shadow_manager>(client, org_kde_kwin_shadow_manager_interface);
    auto *shadow = client.keep(org_kde_kwin_shadow_manager_create(manager, window.surface));
    Buffer corner(client, 4, 5, blueWord, false);
    Buffer edge(client, 2, 2, greenWord);
    org_kde_kwin_shadow_attach_top_left(shadow, corner.proxy);
    org_kde_kwin_shadow_attach_top_right(shadow, corner.proxy);
    org_kde_kwin_shadow_attach_bottom_left(shadow, corner.proxy);
    org_kde_kwin_shadow_attach_bottom_right(shadow, corner.proxy);
    org_kde_kwin_shadow_attach_top(shadow, edge.proxy);
    org_kde_kwin_shadow_attach_right(shadow, edge.proxy);
    org_kde_kwin_shadow_attach_bottom(shadow, edge.proxy);
    org_kde_kwin_shadow_attach_left(shadow, edge.proxy);
    org_kde_kwin_shadow_set_left_offset(shadow, wl_fixed_from_int(3));
    org_kde_kwin_shadow_set_top_offset(shadow, wl_fixed_from_int(3));
    org_kde_kwin_shadow_set_right_offset(shadow, wl_fixed_from_int(3));
    org_kde_kwin_shadow_set_bottom_offset(shadow, wl_fixed_from_int(3));

    const auto commit = [&](wl_surface *surface) {
        Frame shown(client, surface);
        wl_surface_commit(surface);
        shown.wait(client);
    };
    commit(window.surface);
    pixel(world, x - 3, y - 3, black);
    org_kde_kwin_shadow_commit(shadow);
    client.sync();
    pixel(world, x - 3, y - 3, black);
    commit(window.surface);
    pixel(world, x - 3, y - 3, blue);
    pixel(world, x + 30, y - 3, green);
    pixel(world, x + 62, y - 3, blue);
    pixel(world, x + 62, y + 24, green);
    pixel(world, x + 62, y + 50, blue);
    pixel(world, x + 30, y + 50, green);
    pixel(world, x - 3, y + 50, blue);
    pixel(world, x - 3, y + 24, green);
    pixel(world, x, y, red);

    for (float scale = 1; scale < 2; scale += 0.05f) {
        std::vector<kengine::Rect> parts;
        for (const auto &item : world.engine.desktop().scene().frame({{0, 0, width, height}, scale}, world.now).items) {
            if (item.buffer && item.buffer->width() <= 5) {
                parts.push_back(item.rect);
            }
        }
        CHECK(parts.size() == 8);
        for (size_t i = 0; i < parts.size(); ++i) {
            CHECK(std::ranges::none_of(std::span(parts).first(i), [&](const kengine::Rect &other) { return !other.intersected(parts[i]).empty(); }));
        }
    }

    world.aim(x + 12, y + 12);
    client.wait([&] { return input.under == window.surface; });
    world.aim(x - 2, y - 2);
    client.wait([&] { return !input.under; });
    world.aim(4, 4);

    Window other(client);
    other.configure(client);
    Buffer second(client, 30, 20, redWord);
    auto *secondShadow = client.keep(org_kde_kwin_shadow_manager_create(manager, other.surface));
    org_kde_kwin_shadow_attach_top_left(secondShadow, corner.proxy);
    org_kde_kwin_shadow_set_top_offset(secondShadow, wl_fixed_from_int(7));
    org_kde_kwin_shadow_commit(secondShadow);
    painted(client, other.surface, second);
    const auto smaller = world.focused();
    pixel(world, static_cast<int>(smaller.x) + 1, static_cast<int>(smaller.y) - 6, blue);

    Window low(client);
    low.configure(client);
    Buffer flat(client, 30, 6, redWord);
    Buffer striped(client, 4, 8, blueWord, false);
    for (const int row : {0, 1, 2, 5, 6, 7}) {
        striped.row(row, greenWord);
    }
    auto *lowShadow = client.keep(org_kde_kwin_shadow_manager_create(manager, low.surface));
    org_kde_kwin_shadow_attach_top_left(lowShadow, striped.proxy);
    org_kde_kwin_shadow_attach_top_right(lowShadow, striped.proxy);
    org_kde_kwin_shadow_attach_bottom_left(lowShadow, striped.proxy);
    org_kde_kwin_shadow_attach_bottom_right(lowShadow, striped.proxy);
    org_kde_kwin_shadow_attach_left(lowShadow, edge.proxy);
    org_kde_kwin_shadow_attach_right(lowShadow, edge.proxy);
    org_kde_kwin_shadow_set_left_offset(lowShadow, wl_fixed_from_int(2));
    org_kde_kwin_shadow_set_right_offset(lowShadow, wl_fixed_from_int(2));
    org_kde_kwin_shadow_commit(lowShadow);
    painted(client, low.surface, flat);
    const auto thin = world.focused();
    const auto lowX = static_cast<int>(thin.x);
    const auto lowY = static_cast<int>(thin.y);
    for (const int column : {lowX - 2, lowX + 31}) {
        for (int row = 0; row < 6; ++row) {
            pixel(world, column, lowY + row, green);
        }
    }
    org_kde_kwin_shadow_manager_unset(manager, window.surface);
    client.sync();
    pixel(world, x - 3, y - 3, blue);
    commit(window.surface);
    pixel(world, x - 3, y - 3, black);
    client.forget(secondShadow);
    org_kde_kwin_shadow_destroy(secondShadow);
    client.wait([&] { return world.screen.pixel(static_cast<int>(smaller.x) + 1, static_cast<int>(smaller.y) - 6) == red; });
}
