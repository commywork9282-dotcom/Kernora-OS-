// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void shortcutInhibitor()
{
    World world;
    int sockets[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sockets) == 0);
    CHECK(world.engine.server().adopt(kdp::UniqueFd(sockets[0]), 1));
    kdp::Channel shell{kdp::UniqueFd(sockets[1])};
    kdp::connection::hello(shell, 1, kdp::kdp_version, "test shortcuts");
    kdp::connection::get_desk(shell, 1, 2);
    const uint32_t chords[] = {1, 0xffc5, 0, 1};
    kdp::desk::set_shortcuts(shell, 2, std::as_bytes(std::span(chords)));
    CHECK(shell.flush());

    Client client(&world);
    CHECK(client.inhibition);
    Input keys(client);
    Window window(client);
    unsigned activated = 0;
    auto *inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(client.inhibition, window.surface, client.seat);
    static const zwp_keyboard_shortcuts_inhibitor_v1_listener listener{
        [](void *data, zwp_keyboard_shortcuts_inhibitor_v1 *) { ++*static_cast<unsigned *>(data); },
        [](void *, zwp_keyboard_shortcuts_inhibitor_v1 *) { CHECK(false); },
    };
    zwp_keyboard_shortcuts_inhibitor_v1_add_listener(inhibitor, &listener, &activated);
    window.configure(client);
    CHECK(activated == 0);
    Buffer color(client, 80, 60, redWord);
    color.commit(window.surface);
    client.wait([&] { return activated == 1 && keys.focus == window.surface; });

    const auto send = [&](uint32_t code) {
        world.screen.input().keyChanged(world.now, code, true);
        world.screen.input().keyChanged(world.now, code, false);
    };
    send(KEY_F8);
    client.wait([&] { return keys.keys.size() == 2; });
    CHECK(keys.keys[0].first == KEY_F8 && keys.keys[1].first == KEY_F8);

    zwp_keyboard_shortcuts_inhibitor_v1_destroy(inhibitor);
    client.sync();
    world.turn();
    send(KEY_F8);
    send(KEY_Q);
    client.wait([&] { return !keys.keys.empty() && keys.keys.back().first == KEY_Q && !keys.keys.back().second; });
    CHECK(keys.keys.size() == 4 && keys.keys[2].first == KEY_Q);
    CHECK(shell.receive());
    unsigned grabbed = 0;
    while (auto event = shell.next()) {
        if (event->object() == 2 && event->opcode() == kdp::DeskEvent::shortcut) {
            ++grabbed;
        }
    }
    CHECK(grabbed == 2);
}
