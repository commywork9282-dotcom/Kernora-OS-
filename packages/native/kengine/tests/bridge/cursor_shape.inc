// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct CursorFixture {
    uint32_t nominal;
    uint32_t side;
    uint32_t delay;
    uint32_t pixel;
};

void cursorFile(const std::filesystem::path &path, std::initializer_list<CursorFixture> images)
{
    constexpr uint32_t type = 0xfffd0002;
    std::ofstream output(path, std::ios::binary);
    const auto word = [&](uint32_t value) {
        for (unsigned shift : {0, 8, 16, 24}) {
            output.put(static_cast<char>(value >> shift));
        }
    };
    for (uint32_t value : {0x72756358u, 16u, 0x10000u, static_cast<uint32_t>(images.size())}) {
        word(value);
    }
    uint32_t offset = 16 + static_cast<uint32_t>(images.size()) * 12;
    for (const auto &image : images) {
        word(type);
        word(image.nominal);
        word(offset);
        offset += 36 + image.side * image.side * 4;
    }
    for (const auto &image : images) {
        for (uint32_t value : {36u, type, image.nominal, 1u, image.side, image.side, 1u, 2u, image.delay}) {
            word(value);
        }
        for (uint32_t i = 0; i < image.side * image.side; ++i) {
            word(image.pixel);
        }
    }
    CHECK(output.good());
}

uint32_t cursorWidth(World &world)
{
    const auto frame = world.engine.desktop().scene().frame({{0, 0, width, height}, 1}, world.now);
    for (const auto &item : frame.items) {
        if (item.layer >> 32 == 0 && item.buffer) {
            return item.buffer->width();
        }
    }
    return 0;
}

void themedCursor()
{
    Directory themeDir;
    const auto root = std::filesystem::path(themeDir.path);
    std::filesystem::create_directories(root / "child");
    std::filesystem::create_directories(root / "parent/cursors");
    std::ofstream(root / "child/index.theme") << "[Icon Theme]\nInherits=child, parent\n";
    const auto images = root / "parent/cursors";
    cursorFile(images / "left_ptr", {{24, 9, 100, blueWord}, {48, 18, 100, blueWord}});
    cursorFile(images / "closedhand", {{24, 11, 100, greenWord}});
    cursorFile(images / "top_left_corner", {{24, 12, 100, greenWord}});
    cursorFile(images / "watch", {{24, 6, 100, greenWord}, {24, 7, 200, redWord}, {48, 14, 100, greenWord}});
    cursorFile(images / "broken", {{24, 8, 100, greenWord}});
    std::filesystem::resize_file(images / "broken", std::filesystem::file_size(images / "broken") - 1);
    CHECK(kengine::readXcursor(images / "broken", 24).empty());
    CHECK(kengine::readXcursor(images / "watch", 40).front().buffer->width() == 14);
    CHECK(setenv("XCURSOR_PATH", themeDir.path.c_str(), 1) == 0);
    kengine::CursorTheme theme("child", 24);
    CHECK(theme.at(6, 1, 0)->buffer->width() == 6);
    CHECK(theme.at(6, 1, 99999999)->buffer->width() == 6);
    CHECK(theme.at(6, 1, 100000000)->buffer->width() == 7);
    CHECK(theme.at(6, 1, 299999999)->buffer->width() == 7);
    CHECK(theme.at(6, 1, 300000000)->buffer->width() == 6);

    World world(false, "child");
    Client client(&world);
    Window window(client);
    Input input(client);
    window.configure(client);
    Buffer buffer(client, 60, 56, redWord);
    painted(client, window.surface, buffer);
    const auto area = world.focused();
    world.aim(area.x + 5, area.y + 5);
    client.wait([&] { return input.under == window.surface; });
    auto *manager = global<wp_cursor_shape_manager_v1>(client, wp_cursor_shape_manager_v1_interface);
    auto *device = client.keep(wp_cursor_shape_manager_v1_get_pointer(manager, input.pointer));
    CHECK(cursorWidth(world) == 9);
    wp_cursor_shape_device_v1_set_shape(device, input.enterSerial + 1, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT);
    client.sync();
    CHECK(cursorWidth(world) == 9);
    wp_cursor_shape_device_v1_set_shape(device, input.enterSerial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT);
    world.until([&] { CHECK(client.dispatch() >= 0); return cursorWidth(world) == 6; });
    world.until([&] { return cursorWidth(world) == 7; });

    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    client.wait([&] { return input.buttonSerial != 0; });
    xdg_toplevel_move(window.toplevel, client.seat, input.buttonSerial);
    world.until([&] { CHECK(client.dispatch() >= 0); return cursorWidth(world) == 11; });
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    const auto beforeMove = input.enterSerial;
    client.wait([&] { return input.under == window.surface && input.enterSerial != beforeMove && cursorWidth(world) == 9; });
    const auto beforeResize = input.buttonSerial;
    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    client.wait([&] { return input.buttonSerial != beforeResize; });
    xdg_toplevel_resize(window.toplevel, client.seat, input.buttonSerial, XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT);
    world.until([&] { CHECK(client.dispatch() >= 0); return cursorWidth(world) == 12; });
    const auto beforeEnter = input.enterSerial;
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    client.wait([&] { return input.under == window.surface && input.enterSerial != beforeEnter; });
    wp_cursor_shape_device_v1_set_shape(device, input.enterSerial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT);
    world.until([&] { CHECK(client.dispatch() >= 0); return cursorWidth(world) == 6; });

    auto &desktop = world.engine.desktop();
    auto output = desktop.screens().begin()->second;
    output.scale = 2;
    desktop.addScreen(output);
    world.until([&] { return cursorWidth(world) == 14; });
}
