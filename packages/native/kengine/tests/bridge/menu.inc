// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void menuTest()
{
    struct MenuWatch : kengine::DeskWatcher {
        void windowChanged(kengine::WindowId id, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
        {
            windows[id] = now;
        }
        void windowClosed(kengine::WindowId id) override
        {
            windows.erase(id);
        }
        void stackChanged(const std::vector<kengine::WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const kengine::Rect &) override {}
        void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
        void menuWanted(kengine::WindowId id, kengine::Point at) override
        {
            menu = {id, at.x, at.y};
            ++menus;
        }
        struct Menu {
            kengine::WindowId id = 0;
            float x = 0;
            float y = 0;
        } menu;
        size_t menus = 0;
        std::map<kengine::WindowId, kengine::WindowInfo> windows;
    } watch;
    World world;
    world.engine.desktop().watch(watch);
    {
        Client client(&world);
        Window window(client);
        window.configure(client);
        Buffer content(client, 80, 60, blueWord);
        content.commit(window.surface);
        client.wait([&] { return watch.windows.size() == 1 && world.engine.desktop().place(watch.windows.begin()->first); });
        const kengine::WindowId first = watch.windows.begin()->first;
        const kengine::Rect place = *world.engine.desktop().place(first);
        xdg_toplevel_show_window_menu(window.toplevel, client.seat, 0, 25, 25);
        client.wait([&] { return watch.menus == 1; });
        CHECK(watch.menu.id == first);
        CHECK(watch.menu.x == place.x + 25 && watch.menu.y == place.y + 25);
        xdg_surface_set_window_geometry(window.shell, 10, 20, 60, 40);
        content.commit(window.surface);
        client.sync();
        xdg_toplevel_show_window_menu(window.toplevel, client.seat, 0, 25, 45);
        client.wait([&] { return watch.menus == 2; });
        CHECK(watch.menu.id == first);
        CHECK(watch.menu.x == place.x + 15 && watch.menu.y == place.y + 25);
    }
    world.clean();
    world.engine.desktop().unwatch(watch);
}
