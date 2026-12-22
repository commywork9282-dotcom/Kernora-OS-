// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
std::string activationToken(Client &client, wl_surface *surface, uint32_t serial)
{
    CHECK(client.activation);
    auto *request = xdg_activation_v1_get_activation_token(client.activation);
    std::string token;
    static const xdg_activation_token_v1_listener listener{
        [](void *data, xdg_activation_token_v1 *, const char *value) { *static_cast<std::string *>(data) = value; },
    };
    xdg_activation_token_v1_add_listener(request, &listener, &token);
    xdg_activation_token_v1_set_serial(request, serial, client.seat);
    xdg_activation_token_v1_set_surface(request, surface);
    xdg_activation_token_v1_set_app_id(request, "org.kernora.ActivationTest");
    xdg_activation_token_v1_commit(request);
    client.wait([&] { return !token.empty(); });
    xdg_activation_token_v1_destroy(request);
    CHECK(token.size() >= 32);
    return token;
}

void activationTest()
{
    World world;
    Client first(&world);
    Input input(first);
    Window issuer(first);
    issuer.configure(first);
    Buffer wide(first, 98, 80, redWord);
    wide.commit(issuer.surface);
    first.wait([&] { return input.focus == issuer.surface; });
    const auto sender = world.focused();
    const auto issuerId = world.engine.desktop().focused();
    world.aim(sender.x + 5, sender.y + 5);
    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    first.wait([&] { return input.buttons.size() == 1; });
    const auto serial = input.buttonSerial;
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    const auto good = activationToken(first, issuer.surface, serial);
    const auto old = activationToken(first, issuer.surface, serial);
    CHECK(good != old);

    Client second(&world);
    Input targetInput(second);
    Window target(second);
    target.configure(second);
    Buffer small(second, 42, 34, blueWord);
    small.commit(target.surface);
    second.wait([&] { return targetInput.focus == target.surface; });
    const auto targetId = world.engine.desktop().focused();
    CHECK(targetId != issuerId);
    const auto unfocused = activationToken(first, issuer.surface, serial);
    xdg_activation_v1_activate(first.activation, unfocused.c_str(), issuer.surface);
    first.sync();
    CHECK(world.engine.desktop().focused() == targetId);

    xdg_activation_v1_activate(first.activation, good.c_str(), issuer.surface);
    first.wait([&] { return input.focus == issuer.surface; });
    CHECK(world.engine.desktop().focused() == issuerId);
    world.engine.desktop().activate(targetId);
    second.wait([&] { return targetInput.focus == target.surface; });
    xdg_activation_v1_activate(first.activation, good.c_str(), issuer.surface);
    first.sync();
    CHECK(world.engine.desktop().focused() == targetId);

    world.now += 11000000000;
    xdg_activation_v1_activate(first.activation, old.c_str(), issuer.surface);
    first.sync();
    CHECK(world.engine.desktop().focused() == targetId);

    world.aim(sender.x + 5, sender.y + 5);
    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    first.wait([&] { return input.focus == issuer.surface && input.buttons.size() == 3; });
    const auto opening = activationToken(first, issuer.surface, input.buttonSerial);
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    Window newWindow(second);
    xdg_activation_v1_activate(second.activation, opening.c_str(), newWindow.surface);
    newWindow.configure(second);
    Buffer another(second, 35, 28, greenWord);
    another.commit(newWindow.surface);
    second.wait([&] { return targetInput.focus == newWindow.surface; });

    Window rejected(first);
    xdg_activation_v1_activate(first.activation, opening.c_str(), rejected.surface);
    rejected.configure(first);
    Buffer visible(first, 31, 27, blueWord);
    visible.commit(rejected.surface);
    first.wait([&] { return input.focus == rejected.surface; });

    auto *duplicate = first.keep(xdg_activation_v1_get_activation_token(first.activation));
    xdg_activation_token_v1_commit(duplicate);
    xdg_activation_token_v1_commit(duplicate);
    expectProtocolError(first, xdg_activation_token_v1_interface, XDG_ACTIVATION_TOKEN_V1_ERROR_ALREADY_USED);
}
