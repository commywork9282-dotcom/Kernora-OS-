// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
bool offered(World &world, const wl_interface &interface)
{
    Client client(&world);
    struct Search {
        std::string_view name;
        bool found = false;
    } search{interface.name};
    static const wl_registry_listener listener{
        [](void *data, wl_registry *, uint32_t, const char *name, uint32_t) {
            auto &wanted = *static_cast<Search *>(data);
            wanted.found = wanted.found || wanted.name == name;
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(client.keep(wl_display_get_registry(client.display)), &listener, &search);
    client.sync();
    return search.found;
}

void deskHasNoContrast()
{
    World world(false, "default", {}, 1.0f, 0, false, {}, true);
    CHECK(offered(world, org_kde_kwin_blur_manager_interface));
    CHECK(!offered(world, org_kde_kwin_contrast_manager_interface));
}

void contrasts()
{
    World world;
    {
        Client client(&world);
        auto *manager = global<org_kde_kwin_contrast_manager>(client, org_kde_kwin_contrast_manager_interface);
        Window window(client);
        window.configure(client);
        Buffer memory(client, 40, 32, redWord);
        painted(client, window.surface, memory);
        auto *contrast = org_kde_kwin_contrast_manager_create(manager, window.surface);
        org_kde_kwin_contrast_set_region(contrast, nullptr);
        org_kde_kwin_contrast_set_contrast(contrast, wl_fixed_from_double(0.2));
        org_kde_kwin_contrast_set_intensity(contrast, wl_fixed_from_double(2));
        org_kde_kwin_contrast_set_saturation(contrast, -1);
        org_kde_kwin_contrast_set_frost(contrast, 1, 2, 3, -4);
        org_kde_kwin_contrast_unset_frost(contrast);
        org_kde_kwin_contrast_commit(contrast);
        wl_surface_commit(window.surface);
        org_kde_kwin_contrast_manager_unset(manager, window.surface);
        org_kde_kwin_contrast_release(contrast);
        client.sync();
        CHECK(wl_display_get_error(client.display) == 0);
    }
    world.clean();
    kengine::Desktop &desktop = world.engine.desktop();
    const auto offers = [&](bool blur, bool contrast) {
        world.until([&] {
            return offered(world, org_kde_kwin_blur_manager_interface) == blur && offered(world, org_kde_kwin_contrast_manager_interface) == contrast;
        }, true, 3s);
    };
    offers(true, true);
    desktop.setBehind(kengine::BlurBehind);
    offers(true, false);
    desktop.setBehind(kengine::ContrastBehind);
    offers(false, true);
    desktop.setBehind(kengine::anyBehind);
    offers(true, true);
    world.clean();
}

void blurs()
{
    using kengine::Rect;
    World world;
    Client client(&world);
    const auto manager = global<org_kde_kwin_blur_manager>(client, org_kde_kwin_blur_manager_interface);

    struct Seen {
        size_t count = 0;
        kengine::Item item;
        kengine::Clip clip;
    };
    const auto seen = [&] {
        const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1}, world.now);
        Seen found;
        for (const kengine::Item &item : frame.items) {
            if (item.blur > 0) {
                ++found.count;
                found.item = item;
                CHECK(item.clip >= 0 && !item.buffer);
                found.clip = frame.clips[item.clip];
            }
        }
        return found;
    };
    const auto commit = [&](wl_surface *surface) {
        Frame shown(client, surface);
        wl_surface_commit(surface);
        shown.wait(client);
    };
    const auto ask = [&](wl_surface *surface, const std::vector<std::array<int, 4>> &rects) {
        auto *region = wl_compositor_create_region(client.compositor);
        for (const auto &[x, y, w, h] : rects) {
            wl_region_add(region, x, y, w, h);
        }
        auto *blur = org_kde_kwin_blur_manager_create(manager, surface);
        org_kde_kwin_blur_set_region(blur, region);
        org_kde_kwin_blur_commit(blur);
        wl_region_destroy(region);
        return blur;
    };
    constexpr int origin = 1 << 20;
    const auto marked = [&](std::vector<std::array<int, 4>> rects, int strength, int corner, int extent) {
        rects.push_back({origin, origin, 1000 + strength, 1000});
        rects.push_back({origin + 100000, origin, 1 + corner * 100, 1000});
        rects.push_back({origin + 300000, origin, 1 + extent * 10, 1000});
        return rects;
    };

    Window front(client);
    front.configure(client);
    Buffer base(client, 60, 48, 0);
    auto *pool = wl_shm_create_pool(client.shm, base.file.get(), base.bytes);
    auto *clear = client.keep(wl_shm_pool_create_buffer(pool, 0, base.w, base.h, base.w * 4, WL_SHM_FORMAT_ARGB8888));
    wl_shm_pool_destroy(pool);
    wl_surface_attach(front.surface, clear, 0, 0);
    auto *blur = ask(front.surface, marked({{0, 5, 60, 30}, {5, 0, 50, 5}}, 1000, 12, 80));
    client.sync();
    CHECK(seen().count == 0);
    commit(front.surface);
    Rect area = world.focused();
    CHECK(area.width == 60 && area.height == 48);
    Seen now = seen();
    CHECK(now.count == 1 && now.item.blur == 34 && std::abs(now.item.zoom - 0.95f) < 0.0001f);
    CHECK((now.item.rect == Rect{area.x, area.y, 60, 80}));
    CHECK((now.item.panes == std::vector<Rect>{{area.x, area.y, 60, 35}}));
    CHECK((now.clip.rect == Rect{area.x, area.y, 60, 35}) && now.clip.corners == kengine::Corners{12, 12, 12, 12});

    auto *half = ask(front.surface, marked({{0, 0, 60, 40}}, 500, 0, 30));
    org_kde_kwin_blur_release(blur);
    commit(front.surface);
    now = seen();
    CHECK(now.count == 1 && now.item.blur == 17 && std::abs(now.item.zoom - 0.975f) < 0.0001f);
    CHECK((now.item.rect == Rect{area.x, area.y, 60, 40}) && now.clip.corners == kengine::Corners{});

    org_kde_kwin_blur_manager_unset(manager, front.surface);
    org_kde_kwin_blur_release(half);
    commit(front.surface);
    CHECK(seen().count == 1);
    auto *again = ask(front.surface, marked({{0, 0, 60, 40}}, 1000, 0, 0));
    commit(front.surface);
    const auto later = std::chrono::steady_clock::now() + 160ms;
    world.until([&] {
        now = seen();
        CHECK(now.count == 1 && now.item.blur == 34 && now.item.zoom == 1);
        return std::chrono::steady_clock::now() > later;
    });
    org_kde_kwin_blur_manager_unset(manager, front.surface);
    org_kde_kwin_blur_release(again);
    commit(front.surface);
    const auto asked = std::chrono::steady_clock::now();
    CHECK(seen().count == 1);
    world.until([&] { return seen().count == 0; });
    CHECK(std::chrono::steady_clock::now() - asked > 60ms);

    Window back(client);
    back.configure(client);
    Buffer edge(client, 140, 100, blueWord);
    for (int y = 50; y < 100; ++y) {
        edge.row(y, redWord);
    }
    painted(client, back.surface, edge);
    const Rect below = world.focused();
    world.engine.desktop().activate(1);
    const int middle = static_cast<int>(below.y) + 50;
    const auto kept = std::exchange(area, *world.engine.desktop().place(1));
    CHECK(area == kept);
    const int left = static_cast<int>(area.x);
    const int top = middle - static_cast<int>(area.y);
    CHECK(top > 10 && top < 38);
    commit(front.surface);
    pixel(world, left + 30, middle - 1, blue);
    pixel(world, left + 30, middle, red);

    blur = ask(front.surface, {{10, top - 6, 20, 12}, {15, top - 6, 25, 4}, {500, 0, 20, 20}});
    commit(front.surface);
    now = seen();
    CHECK(now.count == 1 && now.item.blur == 34 && now.item.zoom == 1 && now.item.panes.size() >= 2);
    float covered = 0;
    for (const Rect &pane : now.item.panes) {
        covered += pane.width * pane.height;
    }
    CHECK(covered == 20 * 12 + 10 * 4);
    for (int x = 40; x < 60; ++x) {
        world.engine.desktop().setPlace(1, {static_cast<float>(x), area.y});
        const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1.05f}, world.now);
        const auto glass = std::ranges::find_if(frame.items, [](const kengine::Item &item) { return item.blur > 0; });
        CHECK(glass != frame.items.end());
        const auto border = [x](int inside) {
            return static_cast<float>(((x + inside) * 105 + 50) / 100);
        };
        CHECK(glass->rect.x == border(10) && glass->rect.right() == border(40));
        CHECK(std::ranges::all_of(glass->panes, [&](const Rect &pane) {
            return (pane.x == border(10) || pane.x == border(15) || pane.x == border(30)) && (pane.right() == border(15) || pane.right() == border(30) || pane.right() == border(40));
        }));
    }
    world.engine.desktop().setPlace(1, {area.x, area.y});
    CHECK(world.screen.pixel(left + 20, middle)[2] > 90 && world.screen.pixel(left + 20, middle)[0] < 165);
    CHECK(world.screen.pixel(left + 38, middle - 4)[0] > 30);
    pixel(world, left + 38, middle - 1, blue);
    pixel(world, left + 9, middle, red);
    pixel(world, left + 20, middle + 6, red);

    auto *deep = ask(front.surface, marked({{0, 0, 60, 48}}, 0, 0, 10));
    commit(front.surface);
    CHECK(seen().count == 0);
    org_kde_kwin_blur_release(deep);
    deep = ask(front.surface, marked({{0, 0, 60, 48}}, 1000, 0, 10));
    commit(front.surface);
    CHECK(std::abs(seen().item.zoom - 0.975f) < 0.0001f);

    auto *whole = org_kde_kwin_blur_manager_create(manager, front.surface);
    org_kde_kwin_blur_set_region(whole, nullptr);
    org_kde_kwin_blur_commit(whole);
    commit(front.surface);
    now = seen();
    CHECK(now.count == 1 && (now.item.rect == area) && (now.clip.rect == area) && now.item.zoom == 1);
    for (auto *old : {blur, deep, whole}) {
        org_kde_kwin_blur_release(old);
    }

    auto *gone = ask(front.surface, {{0, 0, 10, 10}});
    org_kde_kwin_blur_release(gone);
    commit(front.surface);
    world.until([&] { return seen().count == 0; });
    auto *nothing = ask(front.surface, marked({}, 1000, 5, 5));
    commit(front.surface);
    CHECK(seen().count == 0);
    org_kde_kwin_blur_release(nothing);
}
