// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void paletteTest()
{
    struct PaletteWatch : kengine::DeskWatcher {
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
        std::map<kengine::WindowId, kengine::WindowInfo> windows;
    } watch;
    World world;
    world.engine.desktop().watch(watch);
    {
        Client client(&world);
        auto *manager = global<org_kde_kwin_server_decoration_palette_manager>(client, org_kde_kwin_server_decoration_palette_manager_interface);
        Window window(client);
        auto *palette = client.keep(org_kde_kwin_server_decoration_palette_manager_create(manager, window.surface));
        org_kde_kwin_server_decoration_palette_set_palette(palette, "BreezeDark");
        window.configure(client);
        Buffer content(client, 64, 48, blueWord);
        content.commit(window.surface);
        client.wait([&] { return watch.windows.size() == 1 && watch.windows.begin()->second.colours == "BreezeDark"; });
        const kengine::WindowId first = watch.windows.begin()->first;
        org_kde_kwin_server_decoration_palette_set_palette(palette, "BreezeLight");
        client.wait([&] { return watch.windows.at(first).colours == "BreezeLight"; });
        org_kde_kwin_server_decoration_palette_set_palette(palette, "");
        client.wait([&] { return watch.windows.at(first).colours.empty(); });
        org_kde_kwin_server_decoration_palette_set_palette(palette, "First");
        client.wait([&] { return watch.windows.at(first).colours == "First"; });

        Window other(client);
        auto *secondPalette = client.keep(org_kde_kwin_server_decoration_palette_manager_create(manager, other.surface));
        org_kde_kwin_server_decoration_palette_set_palette(secondPalette, "Second");
        other.configure(client);
        Buffer secondContent(client, 48, 40, redWord);
        secondContent.commit(other.surface);
        client.wait([&] {
            return watch.windows.size() == 2 && std::ranges::any_of(watch.windows, [](const auto &entry) { return entry.second.colours == "Second"; });
        });
        kengine::WindowId second = 0;
        for (const auto &[id, info] : watch.windows) {
            if (info.colours == "Second") {
                second = id;
            }
        }
        CHECK(second && watch.windows.at(first).colours == "First");

        client.forget(other.surface);
        wl_surface_destroy(other.surface);
        client.sync();
        CHECK(client.dispatch() >= 0);
        org_kde_kwin_server_decoration_palette_set_palette(secondPalette, "Late");
        client.sync();
        CHECK(client.dispatch() >= 0);

        client.forget(palette);
        org_kde_kwin_server_decoration_palette_release(palette);
        client.wait([&] { return watch.windows.at(first).colours.empty(); });

        Window third(client);
        auto *thirdPalette = client.keep(org_kde_kwin_server_decoration_palette_manager_create(manager, third.surface));
        org_kde_kwin_server_decoration_palette_set_palette(thirdPalette, "Third");
        third.configure(client);
        Buffer thirdContent(client, 40, 32, greenWord);
        thirdContent.commit(third.surface);
        client.wait([&] { return std::ranges::any_of(watch.windows, [](const auto &entry) { return entry.second.colours == "Third"; }); });
    }
    world.clean();
    world.engine.desktop().unwatch(watch);
}
