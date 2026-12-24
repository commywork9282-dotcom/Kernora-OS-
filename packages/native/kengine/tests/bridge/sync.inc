// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Synced {
    Synced(Client &owner, wl_surface *surface)
        : client(owner)
        , manager(global<wp_linux_drm_syncobj_manager_v1>(client, wp_linux_drm_syncobj_manager_v1_interface))
        , object(client.keep(wp_linux_drm_syncobj_manager_v1_get_surface(manager, surface)))
        , ready(timeline(0))
        , last(timeline(1))
    {
    }
    wp_linux_drm_syncobj_timeline_v1 *timeline(uint8_t which)
    {
        const kdp::UniqueFd file(memfd_create("timeline", MFD_CLOEXEC));
        CHECK(write(file.get(), &which, 1) == 1);
        return client.keep(wp_linux_drm_syncobj_manager_v1_import_timeline(manager, file.get()));
    }
    void acquire(uint64_t number)
    {
        wp_linux_drm_syncobj_surface_v1_set_acquire_point(object, ready, static_cast<uint32_t>(number >> 32), static_cast<uint32_t>(number));
    }
    void release(uint64_t number)
    {
        wp_linux_drm_syncobj_surface_v1_set_release_point(object, last, static_cast<uint32_t>(number >> 32), static_cast<uint32_t>(number));
    }
    Client &client;
    wp_linux_drm_syncobj_manager_v1 *manager;
    wp_linux_drm_syncobj_surface_v1 *object;
    wp_linux_drm_syncobj_timeline_v1 *ready;
    wp_linux_drm_syncobj_timeline_v1 *last;
};

void syncTest()
{
    constexpr uint64_t high = uint64_t{3} << 32;
    Tracks both;
    tracks = &both;
    {
        World world;
        Track &ready = both.all[0];
        Track &last = both.all[1];
        {
            Client client(&world);
            Window window(client);
            window.configure(client);
            Buffer first(client, 60, 40, redWord);
            Buffer second(client, 60, 40, greenWord);
            Buffer third(client, 60, 40, blueWord);
            painted(client, window.surface, first);
            const auto place = world.focused();
            const int x = static_cast<int>(place.x) + 5;
            const int y = static_cast<int>(place.y) + 5;
            pixel(world, x, y, red);

            Synced sync(client, window.surface);
            sync.acquire(high + 1);
            sync.release(high + 1);
            Frame shown(client, window.surface);
            second.commit(window.surface);
            client.wait([&] { return ready.waiting() == 1; });
            for (int i = 0; i < 40; ++i) {
                client.sync();
                world.turn();
                pixel(world, x, y, red);
            }
            CHECK(shown.count == 0 && first.releases == 0);
            ready.reach(high);
            client.sync();
            world.turn();
            pixel(world, x, y, red);
            ready.reach(high + 1);
            shown.wait(client);
            pixel(world, x, y, green);
            client.wait([&] { return first.releases == 1; });
            CHECK(last.at() == 0);

            sync.acquire(high + 1);
            sync.release(high + 1);
            sync.release(high + 2);
            painted(client, window.surface, third);
            pixel(world, x, y, blue);
            client.wait([&] { return last.at() == high + 1; });

            wl_surface *child = client.surface();
            auto *role = client.keep(wl_subcompositor_get_subsurface(client.subcompositor, child, window.surface));
            CHECK(role);
            Synced inner(client, child);
            Buffer small(client, 20, 20, redWord);
            inner.acquire(1);
            inner.release(high + 4);
            small.commit(child);
            client.sync();
            CHECK(last.at() == high + 1);
            Buffer smaller(client, 20, 20, greenWord);
            inner.acquire(high + 9);
            inner.release(high + 5);
            smaller.commit(child);
            client.wait([&] { return last.at() == high + 4; });
            Frame together(client, window.surface);
            wl_surface_commit(window.surface);
            client.wait([&] { return ready.waiting() == 1; });
            client.sync();
            pixel(world, x, y, blue);
            ready.reach(high + 9);
            together.wait(client);
            pixel(world, x, y, green);

            wl_surface_attach(child, nullptr, 0, 0);
            wl_surface_commit(child);
            sync.acquire(1);
            sync.release(high + 3);
            painted(client, window.surface, first);
            pixel(world, x, y, red);
        }
        world.until([&] { return last.at() == high + 5; });
        world.clean();
    }
    tracks = nullptr;
}

void syncErrors()
{
    Tracks both;
    tracks = &both;
    {
        World world;
        {
            Client survivor(&world);
            Window window(survivor);
            window.configure(survivor);
            Buffer buffer(survivor, 30, 24, greenWord);
            painted(survivor, window.surface, buffer);
            const auto &manager = wp_linux_drm_syncobj_manager_v1_interface;
            const auto &surface = wp_linux_drm_syncobj_surface_v1_interface;
            reject(world, manager, WP_LINUX_DRM_SYNCOBJ_MANAGER_V1_ERROR_SURFACE_EXISTS, [](ErrorCase &test) {
                auto &toplevel = test.toplevel();
                Synced one(test.client, toplevel.surface);
                test.client.keep(wp_linux_drm_syncobj_manager_v1_get_surface(one.manager, toplevel.surface));
            });
            reject(world, manager, WP_LINUX_DRM_SYNCOBJ_MANAGER_V1_ERROR_INVALID_TIMELINE, [](ErrorCase &test) {
                Synced(test.client, test.toplevel().surface).timeline(7);
            });
            const auto wrong = [&](uint32_t code, const std::function<void(Synced &)> &points, bool attached = true, const std::source_location &location = std::source_location::current()) {
                reject(world, surface, code, [&](ErrorCase &test) {
                    auto &toplevel = test.toplevel(true);
                    Synced sync(test.client, toplevel.surface);
                    points(sync);
                    if (attached) {
                        test.pixels().commit(toplevel.surface);
                    } else {
                        wl_surface_commit(toplevel.surface);
                    }
                }, location);
            };
            wrong(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_ACQUIRE_POINT, [](Synced &sync) { sync.release(1); });
            wrong(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_RELEASE_POINT, [](Synced &sync) { sync.acquire(1); });
            wrong(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_BUFFER, [](Synced &sync) { sync.acquire(1); }, false);
            wrong(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_CONFLICTING_POINTS, [](Synced &sync) {
                sync.acquire(5);
                wp_linux_drm_syncobj_surface_v1_set_release_point(sync.object, sync.ready, 0, 5);
            });
            both.memoryToo = false;
            wrong(WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_UNSUPPORTED_BUFFER, [](Synced &sync) {
                sync.acquire(1);
                sync.release(1);
            });
            both.memoryToo = true;
            reject(world, surface, WP_LINUX_DRM_SYNCOBJ_SURFACE_V1_ERROR_NO_SURFACE, [](ErrorCase &test) {
                wl_surface *lost = test.client.surface();
                Synced sync(test.client, lost);
                test.client.forget(lost);
                wl_surface_destroy(lost);
                sync.acquire(1);
            });
            survivor.sync();
        }
        world.clean();
    }
    tracks = nullptr;
}
