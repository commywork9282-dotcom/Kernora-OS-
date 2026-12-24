// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void pixel(World &world, int x, int y, const Pixel &color,
           const std::source_location &location = std::source_location::current())
{
    const auto actual = world.screen.pixel(x, y);
    if (actual != color) {
        std::fprintf(stderr, "pixel (%d, %d) = (%u, %u, %u, %u), wanted (%u, %u, %u, %u)\n",
                     x, y, actual[0], actual[1], actual[2], actual[3], color[0], color[1], color[2], color[3]);
        check(false, "unexpected pixel", location);
    }
}

void painted(Client &client, wl_surface *surface, Buffer &buffer)
{
    Frame frame(client, surface);
    buffer.commit(surface);
    frame.wait(client);
}

void changes(World &world, bool sealed)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer first(client, 60, 40, redWord, sealed);
    painted(client, window.surface, first);
    const auto place = world.focused();
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    Buffer second(client, 60, 40, greenWord, sealed);
    const auto put = [&](Buffer &buffer, const auto &tell) {
        Frame frame(client, window.surface);
        wl_surface_attach(window.surface, buffer.proxy, 0, 0);
        tell();
        wl_surface_commit(window.surface);
        frame.wait(client);
    };
    put(second, [&] { wl_surface_damage_buffer(window.surface, 10, 10, 20, 5); });
    pixel(world, x + 10, y + 10, green);
    pixel(world, x + 29, y + 14, green);
    pixel(world, x + 30, y + 14, red);
    pixel(world, x + 9, y + 10, red);
    pixel(world, x + 10, y + 15, red);
    client.wait([&] { return first.releases == 1; });
    put(first, [&] { wl_surface_damage(window.surface, 0, 0, 12, 12); });
    pixel(world, x + 11, y + 11, red);
    pixel(world, x + 12, y + 11, green);
    client.wait([&] { return second.releases == 1; });
    put(second, [&] {
        wl_surface_damage_buffer(window.surface, 0, 30, 5, 5);
        wl_surface_damage_buffer(window.surface, 50, 0, 5, 5);
    });
    pixel(world, x, y + 30, green);
    pixel(world, x + 4, y + 34, green);
    pixel(world, x + 50, y, green);
    pixel(world, x + 54, y + 4, green);
    pixel(world, x + 25, y + 20, red);
    client.wait([&] { return first.releases == 2; });
    put(second, [] {});
    pixel(world, x, y, green);
    pixel(world, x + 59, y + 39, green);

}

void windows(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer first(client, 40, 30, redWord);
    painted(client, window.surface, first);
    const auto normal = world.focused();
    CHECK(normal.width == 40 && normal.height == 30);
    const int x = static_cast<int>(normal.x);
    const int y = static_cast<int>(normal.y);
    pixel(world, x, y, red);
    pixel(world, x - 1, y, black);
    CHECK(first.releases == 0);

    int configs = window.configures;
    xdg_toplevel_set_maximized(window.toplevel);
    client.wait([&] { return window.configures > configs && window.state(XDG_TOPLEVEL_STATE_MAXIMIZED); });
    CHECK(window.w == width && window.h == height);
    Buffer maximized(client, width, height, greenWord);
    painted(client, window.surface, maximized);
    client.wait([&] { return first.releases == 1; });
    pixel(world, 100, 95, green);

    configs = window.configures;
    xdg_toplevel_unset_maximized(window.toplevel);
    client.wait([&] { return window.configures > configs && !window.state(XDG_TOPLEVEL_STATE_MAXIMIZED); });
    painted(client, window.surface, first);
    client.wait([&] { return maximized.releases == 1; });
    CHECK(world.focused() == normal);

    const auto oldWindow = world.engine.desktop().focused();
    wl_surface_attach(window.surface, nullptr, 0, 0);
    wl_surface_commit(window.surface);
    client.wait([&] { return first.releases == 2 && world.engine.desktop().focused() == 0; });
    CHECK(!world.engine.desktop().place(oldWindow));
    world.until([&] { return world.screen.pixel(x, y) == black; });

    xdg_surface_set_window_geometry(window.shell, 4, 3, 36, 27);
    window.configure(client);
    painted(client, window.surface, first);
    const auto again = world.focused();
    CHECK(again.width == 36 && again.height == 27);
    pixel(world, static_cast<int>(again.x) - 4, static_cast<int>(again.y) - 3, red);
    pixel(world, static_cast<int>(again.x) - 5, static_cast<int>(again.y) - 3, black);

    Frame firstFrame(client, window.surface);
    OnScreen seen(client, window.surface);
    client.sync(false);
    CHECK(firstFrame.count == 0);
    wl_surface_commit(window.surface);
    client.wait([&] { return firstFrame.count == 1; }, false);
    CHECK(world.screen.waiting());
    client.sync(false);
    CHECK(seen.count == 0);
    client.wait([&] { return seen.count == 1; });
    CHECK(seen.milliseconds == firstFrame.time);
    firstFrame.wait(client);
    Frame nextFrame(client, window.surface);
    wl_surface_commit(window.surface);
    nextFrame.wait(client);
    CHECK(nextFrame.time - firstFrame.time == 16 || nextFrame.time - firstFrame.time == 17);

    xdg_toplevel_set_minimized(window.toplevel);
    client.wait([&] { return window.state(XDG_TOPLEVEL_STATE_SUSPENDED); });
    Frame idle(client, window.surface);
    Frame together(client, window.surface);
    const auto before = std::chrono::steady_clock::now();
    wl_surface_commit(window.surface);
    client.sync();
    CHECK(idle.count == 0 && together.count == 0);
    idle.wait(client);
    together.wait(client);
    CHECK(std::chrono::steady_clock::now() - before >= 950ms);
    CHECK(idle.time == together.time);
    Frame later(client, window.surface);
    wl_surface_commit(window.surface);
    later.wait(client);
    CHECK(later.time - idle.time >= 950);
}

bool usesPool(World &world, const Buffer &buffer)
{
    const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1}, world.now);
    const auto item = std::ranges::find_if(frame.items, [&](const kengine::Item &candidate) {
        return (candidate.layer >> 32) == world.connections && candidate.buffer;
    });
    CHECK(item != frame.items.end() && item->buffer->pixels());
    const auto address = reinterpret_cast<uintptr_t>(item->buffer->pixels()->data.data());

    struct stat pool {};
    CHECK(fstat(buffer.file.get(), &pool) == 0);
    std::ifstream maps("/proc/self/maps");
    CHECK(maps);
    std::string line;
    while (std::getline(maps, line)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        unsigned long long inode = 0;
        unsigned int majorNumber = 0;
        unsigned int minorNumber = 0;
        if (std::sscanf(line.c_str(), "%llx-%llx %*s %*s %x:%x %llu", &start, &end, &majorNumber, &minorNumber, &inode) == 5 &&
            address >= start && address < end) {
            return pool.st_ino == inode && pool.st_dev == makedev(majorNumber, minorNumber);
        }
    }
    CHECK(false);
    return false;
}

void sharedMemory(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer copied(client, 20, 12, redWord, false);
    const int seals = fcntl(copied.file.get(), F_GET_SEALS);
    CHECK(seals < 0 || !(seals & F_SEAL_SHRINK));
    painted(client, window.surface, copied);
    CHECK(copied.releases == 1 && !usesPool(world, copied));
    const auto area = world.focused();
    const int x = static_cast<int>(area.x) + 3;
    const int y = static_cast<int>(area.y);
    pixel(world, x, y + 4, red);

    for (int update = 0; update < 3; ++update) {
        const int row = 4 + update;
        copied.row(row, greenWord);
        if (update == 2) {
            copied.row(9, blueWord);
        }
        Frame shown(client, window.surface);
        wl_surface_attach(window.surface, copied.proxy, 0, 0);
        if (update % 2) {
            wl_surface_damage(window.surface, 0, row, 20, 1);
        } else {
            wl_surface_damage_buffer(window.surface, 0, row, 20, 1);
        }
        wl_surface_commit(window.surface);
        shown.wait(client);
        CHECK(copied.releases == update + 2);
        pixel(world, x, y + 3, red);
        for (int changed = 4; changed <= row; ++changed) {
            pixel(world, x, y + changed, green);
        }
        pixel(world, x, y + row + 1, red);
        pixel(world, x, y + 9, red);
    }

    Buffer sealed(client, 20, 12, blueWord);
    CHECK((fcntl(sealed.file.get(), F_GET_SEALS) & F_SEAL_SHRINK) != 0);
    painted(client, window.surface, sealed);
    CHECK(sealed.releases == 0 && usesPool(world, sealed));
    pixel(world, x, y + 4, blue);
    painted(client, window.surface, copied);
    client.wait([&] { return sealed.releases == 1; });
    CHECK(copied.releases == 5);
}

void viewport(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer buffer(client, 24, 16, redWord);
    for (int y = 4; y < 12; ++y) {
        buffer.row(y, blueWord);
    }
    auto *view = client.keep(wp_viewporter_get_viewport(client.viewporter, window.surface));
    wl_surface_set_buffer_scale(window.surface, 2);
    wp_viewport_set_source(view, wl_fixed_from_int(0), wl_fixed_from_int(2), wl_fixed_from_int(12), wl_fixed_from_int(4));
    wp_viewport_set_destination(view, 36, 28);
    painted(client, window.surface, buffer);
    const auto area = world.focused();
    const int x = static_cast<int>(area.x);
    const int y = static_cast<int>(area.y);
    CHECK(area.width == 36 && area.height == 28);
    pixel(world, x + 12, y + 2, blue);
    pixel(world, x + 12, y + 25, blue);
    pixel(world, x + 12, y + 28, black);

    client.forget(view);
    wp_viewport_destroy(view);
    painted(client, window.surface, buffer);
    const auto reset = world.focused();
    CHECK(reset.width == 12 && reset.height == 8);
    pixel(world, x + 6, y + 1, red);
    pixel(world, x + 6, y + 3, blue);
    pixel(world, x + 6, y + 8, black);
}

void opaqueParts(World &world)
{
    using Parts = std::vector<kengine::Box>;
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer buffer(client, 60, 40, redWord);
    const auto told = [&] {
        const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1}, world.now);
        const auto item = std::ranges::find_if(frame.items, [](const kengine::Item &one) { return one.buffer && one.buffer->width() == 60 && one.buffer->height() == 40; });
        CHECK(item != frame.items.end());
        return item == frame.items.end() ? Parts{} : item->opaque;
    };
    const auto say = [&](const Parts &boxes) {
        wl_region *region = wl_compositor_create_region(client.compositor);
        for (const kengine::Box &box : boxes) {
            wl_region_add(region, box.left, box.top, box.right - box.left, box.bottom - box.top);
        }
        wl_surface_set_opaque_region(window.surface, region);
        wl_region_destroy(region);
    };
    painted(client, window.surface, buffer);
    CHECK(told().empty());
    say({{5, 5, 55, 35}, {-10, 30, 20, 130}});
    CHECK(told().empty());
    painted(client, window.surface, buffer);
    CHECK((told() == Parts{{5, 5, 55, 30}, {20, 30, 55, 35}, {0, 30, 20, 40}}));
    wl_surface_set_buffer_scale(window.surface, 2);
    painted(client, window.surface, buffer);
    CHECK((told() == Parts{{10, 10, 60, 40}}));
    wl_surface_set_buffer_scale(window.surface, 1);
    auto *view = client.keep(wp_viewporter_get_viewport(client.viewporter, window.surface));
    wp_viewport_set_destination(view, 40, 40);
    say({{5, 5, 27, 30}});
    painted(client, window.surface, buffer);
    CHECK((told() == Parts{{8, 5, 40, 30}}));
    wp_viewport_set_source(view, wl_fixed_from_int(10), wl_fixed_from_int(20), wl_fixed_from_int(40), wl_fixed_from_int(20));
    painted(client, window.surface, buffer);
    CHECK((told() == Parts{{15, 23, 37, 35}}));
    client.forget(view);
    wp_viewport_destroy(view);
    Parts many;
    for (int at = 0; at < 70; ++at) {
        const int x = at % 10 * 6;
        const int y = at / 10 * 5;
        many.push_back({x, y, x + (at < 6 ? 1 : 3), y + 3});
    }
    say(many);
    painted(client, window.surface, buffer);
    const Parts kept = told();
    CHECK(kept.size() == 64 && std::ranges::all_of(kept, [](const kengine::Box &box) { return box.right - box.left == 3; }));
    wl_surface_set_opaque_region(window.surface, nullptr);
    painted(client, window.surface, buffer);
    CHECK(told().empty());
}

void viewportDamage(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer first(client, 40, 40, redWord);
    auto *view = client.keep(wp_viewporter_get_viewport(client.viewporter, window.surface));
    wp_viewport_set_source(view, wl_fixed_from_int(0), wl_fixed_from_int(0), wl_fixed_from_int(20), wl_fixed_from_int(20));
    wp_viewport_set_destination(view, 40, 40);
    painted(client, window.surface, first);
    const auto area = world.focused();
    const int x = static_cast<int>(area.x);
    const int y = static_cast<int>(area.y);
    Buffer second(client, 40, 40, greenWord);
    Frame frame(client, window.surface);
    wl_surface_attach(window.surface, second.proxy, 0, 0);
    wl_surface_damage(window.surface, 0, 0, 10, 10);
    wl_surface_commit(window.surface);
    frame.wait(client);
    pixel(world, x + 5, y + 5, green);
    pixel(world, x + 30, y + 30, red);
    client.wait([&] { return first.releases == 1; });
    Frame again(client, window.surface);
    wl_surface_attach(window.surface, second.proxy, 0, 0);
    wl_surface_commit(window.surface);
    again.wait(client);
    pixel(world, x + 5, y + 5, green);
    pixel(world, x + 30, y + 30, green);

    wp_viewport_set_source(view, wl_fixed_from_int(10), wl_fixed_from_int(10), wl_fixed_from_int(20), wl_fixed_from_int(20));
    wp_viewport_set_destination(view, 10, 10);
    Buffer third(client, 40, 40, blueWord);
    painted(client, window.surface, third);
    const auto small = world.focused();
    const int left = static_cast<int>(small.x);
    const int top = static_cast<int>(small.y);
    Buffer fourth(client, 40, 40, redWord);
    Frame shrunk(client, window.surface);
    wl_surface_attach(window.surface, fourth.proxy, 0, 0);
    wl_surface_damage(window.surface, 5, 5, 5, 5);
    wl_surface_commit(window.surface);
    shrunk.wait(client);
    pixel(world, left + 7, top + 7, red);
    pixel(world, left + 2, top + 2, blue);
}

void subsurfaces(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer background(client, 32, 24, redWord);
    painted(client, window.surface, background);
    const auto area = world.focused();
    const int x = static_cast<int>(area.x);
    const int y = static_cast<int>(area.y);
    auto *child = client.surface();
    auto *nested = client.surface();
    auto *role = client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
    auto *nestedRole = client.keep(wl_subcompositor_get_subsurface(client.subcompositor, nested, child));
    wl_subsurface_set_position(role, 5, 6);
    wl_subsurface_set_position(nestedRole, 2, 1);
    wl_subsurface_set_desync(nestedRole);
    Buffer childBuffer(client, 12, 10, greenWord);
    Buffer nestedBuffer(client, 4, 4, blueWord);
    nestedBuffer.commit(nested);
    childBuffer.commit(child);
    client.sync();
    pixel(world, x + 8, y + 8, red);
    Frame initial(client, window.surface);
    wl_surface_commit(window.surface);
    initial.wait(client);
    pixel(world, x + 4, y + 6, red);
    pixel(world, x + 5, y + 6, green);
    pixel(world, x + 8, y + 8, blue);

    wl_subsurface_place_below(role, window.surface);
    Frame below(client, window.surface);
    wl_surface_commit(window.surface);
    below.wait(client);
    pixel(world, x + 8, y + 8, red);

    wl_subsurface_place_above(role, window.surface);
    wl_subsurface_set_position(role, 12, 10);
    Frame above(client, window.surface);
    wl_surface_commit(window.surface);
    above.wait(client);
    pixel(world, x + 8, y + 8, red);
    pixel(world, x + 12, y + 10, green);
    pixel(world, x + 14, y + 11, blue);

    wl_subsurface_set_desync(role);
    Frame removed(client, child);
    wl_surface_attach(child, nullptr, 0, 0);
    wl_surface_commit(child);
    removed.wait(client);
    client.wait([&] { return childBuffer.releases == 1; });
    pixel(world, x + 14, y + 11, red);
    Frame restored(client, child);
    childBuffer.commit(child);
    restored.wait(client);
    pixel(world, x + 14, y + 11, blue);
}

void destruction(World &world)
{
    std::array order{0, 1, 2};
    do {
        const auto checkOrder = [&] {
            Client client(&world);
            Window window(client);
            window.configure(client);
            auto *child = client.surface();
            auto *role = client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
            Buffer buffer(client, 16, 12, redWord);
            buffer.commit(child);
            painted(client, window.surface, buffer);
            const auto windowId = world.engine.desktop().focused();
            xdg_toplevel_destroy(window.toplevel);
            client.forget(window.toplevel);
            xdg_surface_destroy(window.shell);
            client.forget(window.shell);
            for (int object : order) {
                if (object == 0) {
                    client.forget(window.surface);
                    wl_surface_destroy(window.surface);
                } else if (object == 1) {
                    client.forget(child);
                    wl_surface_destroy(child);
                } else {
                    client.forget(role);
                    wl_subsurface_destroy(role);
                }
                client.sync();
            }
            world.until([&] { return !world.engine.desktop().place(windowId); });
        };
        checkOrder();
        world.clean();
    } while (std::next_permutation(order.begin(), order.end()));
}

void firstSize(World &world)
{
    Client client(&world);
    Window window(client);
    xdg_toplevel_set_maximized(window.toplevel);
    window.configure(client);
    client.sync();
    CHECK(window.configures == 1);
    CHECK(window.state(XDG_TOPLEVEL_STATE_MAXIMIZED) && window.w > 0 && window.h > 0);
    Buffer picture(client, window.w, window.h, redWord);
    painted(client, window.surface, picture);
    client.wait([&] { return window.state(XDG_TOPLEVEL_STATE_ACTIVATED); });
    client.sync();
    CHECK(window.configures == 2);
}

void surfaces()
{
    World world;
    windows(world);
    world.clean();
    firstSize(world);
    world.clean();
    sharedMemory(world);
    world.clean();
    viewport(world);
    world.clean();
    viewportDamage(world);
    opaqueParts(world);
    world.clean();
    subsurfaces(world);
    world.clean();
    destruction(world);
    world.clean();
    changes(world, true);
    changes(world, false);
}
