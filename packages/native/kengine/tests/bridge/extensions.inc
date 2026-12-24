// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void toplevelIcon(World &world)
{
    struct IconWatch : kengine::DeskWatcher {
        void windowChanged(kengine::WindowId, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
        {
            info = now;
        }
        void windowClosed(kengine::WindowId) override {}
        void stackChanged(const std::vector<kengine::WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const kengine::Rect &) override {}
        void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
        kengine::WindowInfo info;
    } watch;
    world.engine.desktop().watch(watch);
    Client client(&world);
    Window window(client);
    auto *manager = global<xdg_toplevel_icon_manager_v1>(client, xdg_toplevel_icon_manager_v1_interface);
    const xdg_toplevel_icon_manager_v1_listener events{
        [](void *data, xdg_toplevel_icon_manager_v1 *, int32_t size) { static_cast<std::vector<int32_t> *>(data)->push_back(size); },
        [](void *, xdg_toplevel_icon_manager_v1 *) {},
    };
    std::vector<int32_t> preferred;
    xdg_toplevel_icon_manager_v1_add_listener(manager, &events, &preferred);
    auto *icon = client.keep(xdg_toplevel_icon_manager_v1_create_icon(manager));
    Buffer small(client, 16, 16, blueWord);
    Buffer large(client, 48, 48, redWord);
    xdg_toplevel_icon_v1_set_name(icon, "sample-icon");
    xdg_toplevel_icon_v1_add_buffer(icon, small.proxy, 1);
    xdg_toplevel_icon_v1_add_buffer(icon, large.proxy, 2);
    xdg_toplevel_icon_manager_v1_set_icon(manager, window.toplevel, icon);
    window.configure(client);
    Buffer content(client, 64, 48, blueWord);
    content.commit(window.surface);
    client.wait([&] { return bool(watch.info.icon.pictures); });
    CHECK(watch.info.icon.name == "sample-icon");
    const auto &pictures = *watch.info.icon.pictures;
    CHECK(pictures.sizes.size() == 2 && pictures.sizes[0].width == 16 && pictures.sizes[0].scale == 1 && pictures.sizes[1].width == 48 && pictures.sizes[1].scale == 2);
    CHECK(preferred == std::vector<int32_t>{96});
    uint32_t pixel = 0;
    CHECK(pread(pictures.memory.get(), &pixel, sizeof(pixel), 0) == sizeof(pixel) && pixel == (blueWord | 0xff000000));
    CHECK(pread(pictures.memory.get(), &pixel, sizeof(pixel), 16 * 16 * 4) == sizeof(pixel) && pixel == (redWord | 0xff000000));
    xdg_toplevel_icon_manager_v1_set_icon(manager, window.toplevel, nullptr);
    wl_surface_commit(window.surface);
    client.wait([&] { return !watch.info.icon.pictures && watch.info.icon.name.empty(); });
    world.engine.desktop().unwatch(watch);
}

void outputOrder(World &world)
{
    Client client(&world);
    auto *output = global<wl_output>(client, wl_output_interface);
    std::string outputName;
    const wl_output_listener outputListener{
        .geometry = [](void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t) {},
        .mode = [](void *, wl_output *, uint32_t, int32_t, int32_t, int32_t) {},
        .done = [](void *, wl_output *) {},
        .scale = [](void *, wl_output *, int32_t) {},
        .name = [](void *data, wl_output *, const char *name) { *static_cast<std::string *>(data) = name; },
        .description = [](void *, wl_output *, const char *) {},
    };
    wl_output_add_listener(output, &outputListener, &outputName);

    auto *order = global<kde_output_order_v1>(client, kde_output_order_v1_interface);
    struct Reports {
        std::vector<std::string> pending;
        std::vector<std::vector<std::string>> lists;
    } reports;
    const kde_output_order_v1_listener orderListener{
        [](void *data, kde_output_order_v1 *, const char *name) { static_cast<Reports *>(data)->pending.emplace_back(name); },
        [](void *data, kde_output_order_v1 *) {
            auto &found = *static_cast<Reports *>(data);
            found.lists.push_back(std::exchange(found.pending, {}));
        },
    };
    kde_output_order_v1_add_listener(order, &orderListener, &reports);
    client.wait([&] { return !outputName.empty() && reports.lists.size() == 1; });
    CHECK(reports.lists.back() == std::vector<std::string>{outputName});

    const auto main = world.engine.desktop().screens().begin()->first;
    const uint32_t added = main + 20;
    const kengine::Screen extra{added, {width, 0, width, height}, 1, 60000, {}, {}, {}};
    world.engine.server().showOutput(extra);
    client.wait([&] { return reports.lists.size() == 2; });
    const auto addedName = "KDP-" + std::to_string(added);
    CHECK(reports.lists.back() == std::vector<std::string>{outputName, addedName});
    world.engine.server().hideOutput(main, world.now);
    client.wait([&] { return reports.lists.size() == 3; });
    CHECK(reports.lists.back() == std::vector<std::string>{addedName});
    world.engine.server().hideOutput(added, world.now);
    client.wait([&] { return reports.lists.size() == 4; });
    CHECK(reports.lists.back().empty());
}

void dialogs(World &world)
{
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer content(client, 64, 48, blueWord);
    content.commit(window.surface);
    client.sync();
    const auto wait = [&](bool modal) {
        client.sync();
        world.until([&] {
            const auto player = static_cast<const kengine::effects::Stage &>(world.engine.desktop()).player(world.engine.desktop().focused());
            return player && player->type == kengine::WindowType::Normal && bool(player->traits & kengine::Modal) == modal;
        });
    };
    auto *manager = global<xdg_wm_dialog_v1>(client, xdg_wm_dialog_v1_interface);
    auto *dialog = client.keep(xdg_wm_dialog_v1_get_xdg_dialog(manager, window.toplevel));
    wait(false);
    xdg_dialog_v1_set_modal(dialog);
    wait(true);
    xdg_dialog_v1_unset_modal(dialog);
    wait(false);
    xdg_dialog_v1_set_modal(dialog);
    wait(true);
    client.forget(dialog);
    xdg_dialog_v1_destroy(dialog);
    wait(false);
    dialog = client.keep(xdg_wm_dialog_v1_get_xdg_dialog(manager, window.toplevel));
    xdg_dialog_v1_set_modal(dialog);
    client.sync();

    auto *duplicate = client.keep(xdg_wm_dialog_v1_get_xdg_dialog(manager, window.toplevel));
    CHECK(duplicate);
    world.until([&] { return client.dispatch() < 0; });
    const wl_interface *interface = nullptr;
    CHECK(wl_display_get_protocol_error(client.display, &interface, nullptr) == XDG_WM_DIALOG_V1_ERROR_ALREADY_USED);
    CHECK(interface == &xdg_wm_dialog_v1_interface);
}

void foreignParents(World &world)
{
    struct Parents final : kengine::DeskWatcher {
        void windowChanged(kengine::WindowId id, const kengine::WindowInfo *, const kengine::WindowInfo &info) override { windows.insert_or_assign(id, info); }
        void windowClosed(kengine::WindowId id) override { windows.erase(id); }
        void stackChanged(const std::vector<kengine::WindowId> &) override {}
        void desktopShown(bool) override {}
        void roomChanged(uint32_t, const kengine::Rect &) override {}
        void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
        kengine::WindowId called(std::string_view title) const
        {
            const auto found = std::ranges::find_if(windows, [title](const auto &entry) { return entry.second.title == title; });
            return found == windows.end() ? 0 : found->first;
        }
        std::map<kengine::WindowId, kengine::WindowInfo> windows;
    } watch;
    auto &desktop = world.engine.desktop();
    desktop.watch(watch);
    Client owner(&world);
    Window parent(owner);
    xdg_toplevel_set_title(parent.toplevel, "Owner");
    parent.configure(owner);
    Buffer large(owner, 120, 90, blueWord);
    large.commit(parent.surface);
    owner.wait([&] { return watch.called("Owner") != 0; });
    const auto ownerId = watch.called("Owner");
    std::string handle;
    const zxdg_exported_v2_listener exportedEvents{
        [](void *data, zxdg_exported_v2 *, const char *key) { *static_cast<std::string *>(data) = key; },
    };
    auto *exported = owner.keep(zxdg_exporter_v2_export_toplevel(global<zxdg_exporter_v2>(owner, zxdg_exporter_v2_interface), parent.surface));
    zxdg_exported_v2_add_listener(exported, &exportedEvents, &handle);
    owner.wait([&] { return !handle.empty(); });

    Client visitor(&world);
    Window early(visitor);
    Window own(visitor);
    xdg_toplevel_set_title(early.toplevel, "Early");
    xdg_toplevel_set_title(own.toplevel, "Own");
    auto *importer = global<zxdg_importer_v2>(visitor, zxdg_importer_v2_interface);
    auto *borrowed = visitor.keep(zxdg_importer_v2_import_toplevel(importer, handle.c_str()));
    auto *second = visitor.keep(zxdg_importer_v2_import_toplevel(importer, handle.c_str()));
    zxdg_imported_v2_set_parent_of(borrowed, early.surface);
    early.configure(visitor);
    own.configure(visitor);
    Buffer small(visitor, 40, 30, redWord);
    Buffer other(visitor, 40, 30, redWord);
    small.commit(early.surface);
    other.commit(own.surface);
    visitor.wait([&] { return watch.called("Early") && watch.called("Own"); });
    const auto earlyId = watch.called("Early");
    const auto ownId = watch.called("Own");
    const auto parentOf = [&](kengine::WindowId id) { return watch.windows.at(id).parent; };
    CHECK(parentOf(earlyId) == ownerId && parentOf(ownId) == 0);
    visitor.wait([&] { return desktop.place(ownerId) && desktop.place(earlyId); });
    const auto above = desktop.place(ownerId);
    const auto dialog = desktop.place(earlyId);
    CHECK(std::abs(above->x + above->width / 2 - dialog->x - dialog->width / 2) <= 1 && std::abs(above->y + above->height / 2 - dialog->y - dialog->height / 2) <= 1);

    zxdg_imported_v2_set_parent_of(second, own.surface);
    visitor.wait([&] { return parentOf(ownId) == ownerId; });
    xdg_toplevel_set_parent(own.toplevel, early.toplevel);
    visitor.wait([&] { return parentOf(ownId) == earlyId; });
    xdg_toplevel_set_parent(own.toplevel, nullptr);
    visitor.wait([&] { return parentOf(ownId) == ownerId; });
    visitor.forget(second);
    zxdg_imported_v2_destroy(second);
    visitor.wait([&] { return parentOf(ownId) == 0; });
    CHECK(parentOf(earlyId) == ownerId);
    owner.forget(exported);
    zxdg_exported_v2_destroy(exported);
    owner.sync();
    visitor.wait([&] { return parentOf(earlyId) == 0; });
    desktop.unwatch(watch);
}

void foreignSurfaces(World &world)
{
    Client owner(&world);
    Window parent(owner);
    auto *exporter = global<zxdg_exporter_v2>(owner, zxdg_exporter_v2_interface);
    auto *exported = owner.keep(zxdg_exporter_v2_export_toplevel(exporter, parent.surface));
    auto *otherExport = owner.keep(zxdg_exporter_v2_export_toplevel(exporter, parent.surface));
    std::string handle;
    std::string otherHandle;
    const zxdg_exported_v2_listener exportedEvents{
        [](void *data, zxdg_exported_v2 *, const char *key) { *static_cast<std::string *>(data) = key; },
    };
    zxdg_exported_v2_add_listener(exported, &exportedEvents, &handle);
    zxdg_exported_v2_add_listener(otherExport, &exportedEvents, &otherHandle);
    owner.wait([&] { return !handle.empty() && !otherHandle.empty(); });
    CHECK(handle != otherHandle);

    Client visitor(&world);
    Window child(visitor);
    auto *importer = global<zxdg_importer_v2>(visitor, zxdg_importer_v2_interface);
    auto *borrowed = visitor.keep(zxdg_importer_v2_import_toplevel(importer, handle.c_str()));
    auto *alsoBorrowed = visitor.keep(zxdg_importer_v2_import_toplevel(importer, handle.c_str()));
    auto *otherBorrowed = visitor.keep(zxdg_importer_v2_import_toplevel(importer, otherHandle.c_str()));
    auto *invalid = visitor.keep(zxdg_importer_v2_import_toplevel(importer, "unknown"));
    unsigned revoked = 0;
    unsigned otherRevoked = 0;
    unsigned invalidated = 0;
    const zxdg_imported_v2_listener importedEvents{
        [](void *data, zxdg_imported_v2 *) { ++*static_cast<unsigned *>(data); },
    };
    zxdg_imported_v2_add_listener(borrowed, &importedEvents, &revoked);
    zxdg_imported_v2_add_listener(alsoBorrowed, &importedEvents, &revoked);
    zxdg_imported_v2_add_listener(otherBorrowed, &importedEvents, &otherRevoked);
    zxdg_imported_v2_add_listener(invalid, &importedEvents, &invalidated);
    zxdg_imported_v2_set_parent_of(borrowed, child.surface);
    visitor.wait([&] { return invalidated == 1; });
    CHECK(revoked == 0 && otherRevoked == 0);

    owner.forget(exported);
    zxdg_exported_v2_destroy(exported);
    owner.sync();
    visitor.wait([&] { return revoked == 2; });
    CHECK(otherRevoked == 0);
    zxdg_imported_v2_set_parent_of(borrowed, child.surface);
    auto *retired = visitor.keep(zxdg_importer_v2_import_toplevel(importer, handle.c_str()));
    zxdg_imported_v2_add_listener(retired, &importedEvents, &invalidated);
    visitor.wait([&] { return invalidated == 2; });

    owner.forget(parent.toplevel);
    xdg_toplevel_destroy(parent.toplevel);
    owner.sync();
    visitor.wait([&] { return otherRevoked == 1; });
    CHECK(revoked == 2);
}
