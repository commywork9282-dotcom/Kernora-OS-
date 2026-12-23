// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
void contentTypeTest()
{
    World world;
    {
        Client client(&world);
        auto *manager = global<wp_content_type_manager_v1>(client, wp_content_type_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        wp_content_type_v1_set_content_type(orphan, WP_CONTENT_TYPE_V1_TYPE_PHOTO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *second = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        CHECK(second);
        world.until([&] { return client.dispatch() < 0; });
        const wl_interface *interface = nullptr;
        const uint32_t code = wl_display_get_protocol_error(client.display, &interface, nullptr);
        CHECK(code == WP_CONTENT_TYPE_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED);
        CHECK(interface == &wp_content_type_manager_v1_interface);
    }
    world.clean(2);
    {
        Client client(&world);
        auto *manager = global<wp_content_type_manager_v1>(client, wp_content_type_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, surface));
        client.forget(surface);
        wl_surface_destroy(surface);
        client.sync();
        CHECK(client.dispatch() >= 0);
        wp_content_type_v1_set_content_type(orphan, WP_CONTENT_TYPE_V1_TYPE_VIDEO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *fresh = client.surface();
        auto *firstObject = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, fresh));
        wp_content_type_v1_set_content_type(firstObject, WP_CONTENT_TYPE_V1_TYPE_PHOTO);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(firstObject);
        wp_content_type_v1_destroy(firstObject);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *replacement = client.keep(wp_content_type_manager_v1_get_surface_content_type(manager, fresh));
        wp_content_type_v1_set_content_type(replacement, WP_CONTENT_TYPE_V1_TYPE_NONE);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(fresh);
        wl_surface_destroy(fresh);
        client.sync();
    }
    world.clean(2);
}

struct KeyWatch {
    explicit KeyWatch(org_kde_kwin_keystate *watched)
        : watch(watched)
    {
        static const org_kde_kwin_keystate_listener listener{[](void *data, org_kde_kwin_keystate *, uint32_t key, uint32_t state) {
            static_cast<KeyWatch *>(data)->states[key] = state;
        }};
        org_kde_kwin_keystate_add_listener(watch, &listener, this);
    }
    bool is(uint32_t key, uint32_t state) const
    {
        return states.contains(key) && states.at(key) == state;
    }

    org_kde_kwin_keystate *watch;
    std::map<uint32_t, uint32_t> states;
};

void keyStatesTest()
{
    World world;
    Client client(&world);
    Window window(client);
    window.configure(client);
    Buffer base(client, 70, 56, redWord);
    painted(client, window.surface, base);
    Input input(client);
    client.wait([&] { return input.focus == window.surface; });
    Client other(&world);
    KeyWatch now(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface));
    KeyWatch before(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface, {}, 4));
    other.sync();
    CHECK(now.states.empty() && before.states.empty());
    org_kde_kwin_keystate_fetchStates(now.watch);
    org_kde_kwin_keystate_fetchStates(before.watch);
    other.sync();
    CHECK(now.states == (std::map<uint32_t, uint32_t>{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}}));
    CHECK(before.states == (std::map<uint32_t, uint32_t>{{0, 0}, {1, 0}, {2, 0}}));

    const auto key = [&](uint32_t code, bool pressed) {
        world.screen.input().keyChanged(world.now, code, pressed);
    };
    key(KEY_CAPSLOCK, true);
    key(KEY_CAPSLOCK, false);
    other.wait([&] { return now.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED); });
    other.wait([&] { return before.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED); });
    KeyWatch late(global<org_kde_kwin_keystate>(other, org_kde_kwin_keystate_interface));
    org_kde_kwin_keystate_fetchStates(late.watch);
    other.sync();
    CHECK(late.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_LOCKED));

    for (const auto &[code, shown] : std::initializer_list<std::pair<uint32_t, uint32_t>>{{KEY_LEFTSHIFT, ORG_KDE_KWIN_KEYSTATE_KEY_SHIFT},
                                                                                          {KEY_LEFTCTRL, ORG_KDE_KWIN_KEYSTATE_KEY_CONTROL},
                                                                                          {KEY_LEFTALT, ORG_KDE_KWIN_KEYSTATE_KEY_ALT},
                                                                                          {KEY_LEFTMETA, ORG_KDE_KWIN_KEYSTATE_KEY_META}}) {
        key(code, true);
        other.wait([&] { return now.is(shown, ORG_KDE_KWIN_KEYSTATE_STATE_PRESSED); });
        key(code, false);
        other.wait([&] { return now.is(shown, ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED); });
    }
    CHECK(before.states == (std::map<uint32_t, uint32_t>{{0, 2}, {1, 0}, {2, 0}}));

    other.forget(now.watch);
    org_kde_kwin_keystate_destroy(now.watch);
    other.sync();
    now.states.clear();
    key(KEY_CAPSLOCK, true);
    key(KEY_CAPSLOCK, false);
    other.wait([&] { return before.is(ORG_KDE_KWIN_KEYSTATE_KEY_CAPSLOCK, ORG_KDE_KWIN_KEYSTATE_STATE_UNLOCKED); });
    CHECK(now.states.empty());
}

void tearingTest()
{
    World world;
    {
        Client client(&world);
        auto *manager = global<wp_tearing_control_manager_v1>(client, wp_tearing_control_manager_v1_interface);
        auto *surface = client.surface();
        auto *object = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        wp_tearing_control_v1_set_presentation_hint(object, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *again = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        CHECK(again);
        world.until([&] { return client.dispatch() < 0; });
        const wl_interface *interface = nullptr;
        const uint32_t code = wl_display_get_protocol_error(client.display, &interface, nullptr);
        CHECK(code == WP_TEARING_CONTROL_MANAGER_V1_ERROR_TEARING_CONTROL_EXISTS);
        CHECK(interface == &wp_tearing_control_manager_v1_interface);
    }
    world.clean(2);
    {
        Client client(&world);
        auto *manager = global<wp_tearing_control_manager_v1>(client, wp_tearing_control_manager_v1_interface);
        auto *surface = client.surface();
        auto *orphan = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, surface));
        client.forget(surface);
        wl_surface_destroy(surface);
        client.sync();
        CHECK(client.dispatch() >= 0);
        wp_tearing_control_v1_set_presentation_hint(orphan, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_VSYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *fresh = client.surface();
        auto *firstObject = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, fresh));
        wp_tearing_control_v1_set_presentation_hint(firstObject, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(firstObject);
        wp_tearing_control_v1_destroy(firstObject);
        client.sync();
        CHECK(client.dispatch() >= 0);
        auto *replacement = client.keep(wp_tearing_control_manager_v1_get_tearing_control(manager, fresh));
        wp_tearing_control_v1_set_presentation_hint(replacement, 0xffffffffu);
        client.sync();
        CHECK(client.dispatch() >= 0);
        client.forget(fresh);
        wl_surface_destroy(fresh);
        client.sync();
    }
    world.clean(2);
}
