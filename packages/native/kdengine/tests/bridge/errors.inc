// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct ErrorCase {
    explicit ErrorCase(World &world)
        : client(&world)
    {
    }
    Window &toplevel(bool configure = false)
    {
        auto &made = window.emplace(client);
        if (configure) {
            made.configure(client);
        }
        return made;
    }
    Buffer &pixels(bool sealed = true, int extra = 0)
    {
        return buffer.emplace(client, 8, 8, redWord, sealed, extra);
    }
    wl_shm_pool *pool(int bytes = 256)
    {
        if (!buffer) {
            pixels(false);
        }
        return client.keep(wl_shm_create_pool(client.shm, buffer->file.get(), bytes));
    }
    wp_viewport *view(wl_surface *surface)
    {
        return client.keep(wp_viewporter_get_viewport(client.viewporter, surface));
    }

    Client client;
    std::optional<Window> window;
    std::optional<Buffer> buffer;
    std::optional<Popup> popup;
};

void reject(World &world, const wl_interface &expected, uint32_t code, const std::function<void(ErrorCase &)> &request,
            const std::source_location &location = std::source_location::current())
{
    {
        ErrorCase test(world);
        world.until([&] { return world.engine.server().clients() == 3; });
        request(test);
        world.until([&] { return test.client.dispatch() < 0; }, true, 1000ms, location);
        const wl_interface *interface = nullptr;
        uint32_t id = 0;
        const uint32_t actual = wl_display_get_protocol_error(test.client.display, &interface, &id);
        if (wl_display_get_error(test.client.display) != EPROTO || actual != code || (interface && interface != &expected)) {
            std::fprintf(stderr, "wanted %s error %u, received %s error %u on object %u (errno %d)\n",
                         expected.name, code, interface ? interface->name : "unknown", actual, id, wl_display_get_error(test.client.display));
            check(false, "unexpected protocol error", location);
        }
    }
    world.clean(2);
    for (kdengine::LayerId layer = 2; layer < 32; ++layer) {
        CHECK(!world.engine.desktop().scene().exists((world.connections << 32) | layer));
    }
}

void protocolErrors(World &world)
{
    reject(world, wl_surface_interface, WL_SURFACE_ERROR_INVALID_OFFSET, [](ErrorCase &test) {
        wl_surface_attach(test.client.surface(), nullptr, 1, 0);
    });
    reject(world, wl_surface_interface, WL_SURFACE_ERROR_INVALID_TRANSFORM, [](ErrorCase &test) {
        wl_surface_set_buffer_transform(test.client.surface(), -1);
    });
    reject(world, wl_surface_interface, WL_SURFACE_ERROR_INVALID_SCALE, [](ErrorCase &test) {
        wl_surface_set_buffer_scale(test.client.surface(), 0);
    });
    reject(world, wl_shm_interface, WL_SHM_ERROR_INVALID_STRIDE, [](ErrorCase &test) { test.pool(0); });
    reject(world, wl_shm_pool_interface, WL_SHM_ERROR_INVALID_FORMAT, [](ErrorCase &test) {
        test.client.keep(wl_shm_pool_create_buffer(test.pool(), 0, 8, 8, 32, UINT32_MAX));
    });
    reject(world, wl_shm_pool_interface, WL_SHM_ERROR_INVALID_STRIDE, [](ErrorCase &test) {
        test.client.keep(wl_shm_pool_create_buffer(test.pool(), 0, 8, 8, 8, WL_SHM_FORMAT_XRGB8888));
    });
    reject(world, wl_shm_pool_interface, WL_SHM_ERROR_INVALID_FD, [](ErrorCase &test) {
        wl_shm_pool_resize(test.pool(), 128);
    });
    for (bool sealed : {false, true}) {
        reject(world, wl_display_interface, WL_DISPLAY_ERROR_IMPLEMENTATION, [sealed](ErrorCase &test) {
            auto &window = test.toplevel(true);
            Buffer &memory = test.pixels(sealed, 128);
            if (sealed) {
                auto *pool = test.pool(memory.bytes + 256);
                auto *buffer = test.client.keep(wl_shm_pool_create_buffer(pool, 0, 8, 8, 32, WL_SHM_FORMAT_XRGB8888));
                wl_surface_attach(window.surface, buffer, 0, 0);
                wl_surface_commit(window.surface);
            } else {
                CHECK(ftruncate(memory.file.get(), memory.bytes) == 0);
                memory.commit(window.surface);
            }
        });
    }

    reject(world, wl_subcompositor_interface, WL_SUBCOMPOSITOR_ERROR_BAD_PARENT, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        test.client.keep(wl_subcompositor_get_subsurface(test.client.subcompositor, surface, surface));
    });
    reject(world, wl_subcompositor_interface, WL_SUBCOMPOSITOR_ERROR_BAD_SURFACE, [](ErrorCase &test) {
        auto &window = test.toplevel();
        test.client.keep(wl_subcompositor_get_subsurface(test.client.subcompositor, window.surface, test.client.surface()));
    });
    reject(world, wl_subsurface_interface, WL_SUBSURFACE_ERROR_BAD_SURFACE, [](ErrorCase &test) {
        auto *role = test.client.keep(wl_subcompositor_get_subsurface(test.client.subcompositor, test.client.surface(), test.client.surface()));
        wl_subsurface_place_below(role, test.client.surface());
    });
    reject(world, wp_viewporter_interface, WP_VIEWPORTER_ERROR_VIEWPORT_EXISTS, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        test.view(surface);
        test.view(surface);
    });
    reject(world, wp_fractional_scale_manager_v1_interface, WP_FRACTIONAL_SCALE_MANAGER_V1_ERROR_FRACTIONAL_SCALE_EXISTS,
           [](ErrorCase &test) {
               auto *surface = test.client.surface();
               test.client.keep(wp_fractional_scale_manager_v1_get_fractional_scale(test.client.fractional, surface));
               test.client.keep(wp_fractional_scale_manager_v1_get_fractional_scale(test.client.fractional, surface));
           });
    reject(world, wp_viewport_interface, WP_VIEWPORT_ERROR_BAD_VALUE, [](ErrorCase &test) {
        wp_viewport_set_destination(test.view(test.client.surface()), 0, 2);
    });
    reject(world, wp_viewport_interface, WP_VIEWPORT_ERROR_BAD_VALUE, [](ErrorCase &test) {
        wp_viewport_set_source(test.view(test.client.surface()), 0, 0, 1, 0);
    });
    reject(world, wp_viewport_interface, WP_VIEWPORT_ERROR_NO_SURFACE, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        auto *view = test.view(surface);
        test.client.forget(surface);
        wl_surface_destroy(surface);
        wp_viewport_set_destination(view, 1, 1);
    });
    reject(world, wp_viewport_interface, WP_VIEWPORT_ERROR_OUT_OF_BUFFER, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        wp_viewport_set_source(test.view(surface), 0, 0, wl_fixed_from_int(9), wl_fixed_from_int(8));
        test.pixels().commit(surface);
    });
    reject(world, wp_viewport_interface, WP_VIEWPORT_ERROR_BAD_SIZE, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        wp_viewport_set_source(test.view(surface), 0, 0, wl_fixed_from_double(7.5), wl_fixed_from_int(8));
        test.pixels().commit(surface);
    });

    reject(world, xdg_wm_base_interface, XDG_WM_BASE_ERROR_DEFUNCT_SURFACES, [](ErrorCase &test) {
        test.toplevel();
        test.client.forget(test.client.shell);
        xdg_wm_base_destroy(test.client.shell);
    });
    reject(world, xdg_wm_base_interface, XDG_WM_BASE_ERROR_ROLE, [](ErrorCase &test) {
        auto &window = test.toplevel();
        test.client.keep(xdg_wm_base_get_xdg_surface(test.client.shell, window.surface));
    });
    reject(world, xdg_wm_base_interface, XDG_WM_BASE_ERROR_INVALID_SURFACE_STATE, [](ErrorCase &test) {
        auto *surface = test.client.surface();
        test.pixels().attach(surface);
        test.client.keep(xdg_wm_base_get_xdg_surface(test.client.shell, surface));
    });
    reject(world, xdg_wm_base_interface, XDG_WM_BASE_ERROR_INVALID_POSITIONER, [](ErrorCase &test) {
        auto &window = test.window.emplace(test.client, false);
        auto *incomplete = test.client.keep(xdg_wm_base_create_positioner(test.client.shell));
        test.client.keep(xdg_surface_get_popup(window.shell, nullptr, incomplete));
    });
    reject(world, xdg_wm_base_interface, XDG_WM_BASE_ERROR_INVALID_POPUP_PARENT, [](ErrorCase &test) {
        auto &window = test.window.emplace(test.client, false);
        test.client.keep(xdg_surface_get_popup(window.shell, nullptr, positioner(test.client)));
        wl_surface_commit(window.surface);
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_ALREADY_CONSTRUCTED, [](ErrorCase &test) {
        test.client.keep(xdg_surface_get_toplevel(test.toplevel().shell));
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_DEFUNCT_ROLE_OBJECT, [](ErrorCase &test) {
        auto *shell = test.toplevel().shell;
        test.client.forget(shell);
        xdg_surface_destroy(shell);
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_INVALID_SIZE, [](ErrorCase &test) {
        xdg_surface_set_window_geometry(test.toplevel().shell, 0, 0, 0, 1);
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_INVALID_SERIAL, [](ErrorCase &test) {
        xdg_surface_ack_configure(test.toplevel().shell, 0);
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_NOT_CONSTRUCTED, [](ErrorCase &test) {
        test.pixels().commit(test.window.emplace(test.client, false).surface);
    });
    reject(world, xdg_surface_interface, XDG_SURFACE_ERROR_UNCONFIGURED_BUFFER, [](ErrorCase &test) {
        test.pixels().commit(test.toplevel().surface);
    });
    reject(world, xdg_toplevel_interface, XDG_TOPLEVEL_ERROR_INVALID_PARENT, [](ErrorCase &test) {
        auto *top = test.toplevel().toplevel;
        xdg_toplevel_set_parent(top, top);
    });
    reject(world, xdg_toplevel_interface, XDG_TOPLEVEL_ERROR_INVALID_RESIZE_EDGE, [](ErrorCase &test) {
        xdg_toplevel_resize(test.toplevel().toplevel, test.client.seat, 1, UINT32_MAX);
    });
    reject(world, xdg_toplevel_interface, XDG_TOPLEVEL_ERROR_INVALID_SIZE, [](ErrorCase &test) {
        xdg_toplevel_set_min_size(test.toplevel().toplevel, -1, 12);
    });
    reject(world, xdg_toplevel_interface, XDG_TOPLEVEL_ERROR_INVALID_SIZE, [](ErrorCase &test) {
        auto &window = test.toplevel();
        xdg_toplevel_set_min_size(window.toplevel, 20, 20);
        xdg_toplevel_set_max_size(window.toplevel, 10, 10);
        wl_surface_commit(window.surface);
    });
    reject(world, xdg_positioner_interface, XDG_POSITIONER_ERROR_INVALID_INPUT, [](ErrorCase &test) {
        xdg_positioner_set_size(positioner(test.client), 0, 0);
    });
    reject(world, xdg_positioner_interface, XDG_POSITIONER_ERROR_INVALID_INPUT, [](ErrorCase &test) {
        xdg_positioner_set_anchor_rect(positioner(test.client), 0, 0, -1, 1);
    });
    reject(world, xdg_positioner_interface, XDG_POSITIONER_ERROR_INVALID_INPUT, [](ErrorCase &test) {
        xdg_positioner_set_anchor(positioner(test.client), UINT32_MAX);
    });
    reject(world, xdg_positioner_interface, XDG_POSITIONER_ERROR_INVALID_INPUT, [](ErrorCase &test) {
        xdg_positioner_set_gravity(positioner(test.client), UINT32_MAX);
    });
    reject(world, xdg_popup_interface, XDG_POPUP_ERROR_INVALID_GRAB, [](ErrorCase &test) {
        auto &parent = test.toplevel(true);
        painted(test.client, parent.surface, test.pixels());
        auto &popup = test.popup.emplace(test.client, parent, positioner(test.client));
        popup.window.configure(test.client);
        xdg_popup_grab(popup.proxy, test.client.seat, 0);
    });
    reject(world, zxdg_toplevel_decoration_v1_interface, ZXDG_TOPLEVEL_DECORATION_V1_ERROR_ALREADY_CONSTRUCTED,
           [](ErrorCase &test) {
               auto *top = test.toplevel().toplevel;
               test.client.keep(zxdg_decoration_manager_v1_get_toplevel_decoration(test.client.decorations, top));
               test.client.keep(zxdg_decoration_manager_v1_get_toplevel_decoration(test.client.decorations, top));
           });
    reject(world, wl_pointer_interface, WL_POINTER_ERROR_ROLE, [](ErrorCase &test) {
        auto *pointer = test.client.keep(wl_seat_get_pointer(test.client.seat));
        wl_pointer_set_cursor(pointer, 0, test.toplevel().surface, 0, 0);
    });
    reject(world, wl_data_device_interface, WL_DATA_DEVICE_ERROR_ROLE, [](ErrorCase &test) {
        auto *device = test.client.keep(wl_data_device_manager_get_data_device(test.client.dataManager, test.client.seat));
        auto *surface = test.toplevel().surface;
        wl_data_device_start_drag(device, nullptr, surface, surface, 0);
    });
    reject(world, wl_data_device_interface, WL_DATA_DEVICE_ERROR_USED_SOURCE, [](ErrorCase &test) {
        auto *device = test.client.keep(wl_data_device_manager_get_data_device(test.client.dataManager, test.client.seat));
        auto *source = test.client.keep(wl_data_device_manager_create_data_source(test.client.dataManager));
        wl_data_source_offer(source, textType);
        wl_data_device_set_selection(device, source, 0);
        wl_data_device_set_selection(device, source, 0);
    });
}

zwp_linux_buffer_params_v1 *parameters(ErrorCase &test)
{
    CHECK(test.client.dmabuf);
    return test.client.keep(zwp_linux_dmabuf_v1_create_params(test.client.dmabuf));
}

void addPlane(ErrorCase &test, zwp_linux_buffer_params_v1 *params, uint32_t index = 0, uint32_t modifier = 0)
{
    if (!test.buffer) {
        test.pixels();
    }
    zwp_linux_buffer_params_v1_add(params, test.buffer->file.get(), index, 0, 32, 0, modifier);
}

void dmaErrors(World &world)
{
    const auto &paramsInterface = zwp_linux_buffer_params_v1_interface;
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_PLANE_IDX, [](ErrorCase &test) {
        addPlane(test, parameters(test), 4);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_PLANE_SET, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        addPlane(test, params);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_FORMAT, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        addPlane(test, params, 1, 1);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INCOMPLETE, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params, 1);
        zwp_linux_buffer_params_v1_create(params, 8, 8, DmaFeedback::xrgb, 0);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_DIMENSIONS, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        zwp_linux_buffer_params_v1_create(params, 0, 8, DmaFeedback::xrgb, 0);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_ALREADY_USED, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        zwp_linux_buffer_params_v1_create(params, 8, 8, DmaFeedback::xrgb, 0);
        addPlane(test, params, 1);
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_WL_BUFFER, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        test.client.keep(zwp_linux_buffer_params_v1_create_immed(params, 8, 8, 0, 0));
    });
    reject(world, paramsInterface, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_WL_BUFFER, [](ErrorCase &test) {
        auto *params = parameters(test);
        addPlane(test, params);
        test.client.keep(zwp_linux_buffer_params_v1_create_immed(params, 8, 8, DmaFeedback::xrgb, 0));
    });

    {
        ErrorCase test(world);
        auto *params = parameters(test);
        bool refused = false;
        static const zwp_linux_buffer_params_v1_listener listener{
            .created = [](void *, zwp_linux_buffer_params_v1 *, wl_buffer *) { CHECK(false); },
            .failed = [](void *user, zwp_linux_buffer_params_v1 *) { *static_cast<bool *>(user) = true; },
        };
        zwp_linux_buffer_params_v1_add_listener(params, &listener, &refused);
        addPlane(test, params);
        zwp_linux_buffer_params_v1_create(params, 8, 8, DmaFeedback::xrgb, 0);
        test.client.wait([&] { return refused; });
        test.client.sync();
    }
    world.clean(2);
}

void errors()
{
    World world(true);
    {
        Client survivor(&world);
        Window window(survivor);
        window.configure(survivor);
        Buffer buffer(survivor, 30, 24, greenWord);
        painted(survivor, window.surface, buffer);
        const auto windowId = world.engine.desktop().focused();
        protocolErrors(world);
        dmaErrors(world);
        CHECK(world.engine.desktop().focused() == windowId);
        painted(survivor, window.surface, buffer);
    }
    world.clean();
}
