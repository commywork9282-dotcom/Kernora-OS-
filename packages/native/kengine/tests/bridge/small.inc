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
