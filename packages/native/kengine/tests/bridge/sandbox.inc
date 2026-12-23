// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Sandbox {
    Sandbox(World &world, const std::string &name)
        : path(world.directory.path + "/" + name)
        , listening(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0))
    {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        CHECK(listening && path.size() < sizeof(address.sun_path));
        path.copy(address.sun_path, path.size());
        CHECK(bind(listening.get(), reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
        CHECK(listen(listening.get(), 8) == 0);
        int pair[2];
        CHECK(pipe2(pair, O_CLOEXEC) == 0);
        closing = kdp::UniqueFd(pair[0]);
        alive = kdp::UniqueFd(pair[1]);
    }
    wp_security_context_v1 *context(Client &client)
    {
        auto *manager = global<wp_security_context_manager_v1>(client, wp_security_context_manager_v1_interface);
        return client.keep(wp_security_context_manager_v1_create_listener(manager, listening.get(), closing.get()));
    }
    void open(Client &client, const char *application)
    {
        auto *object = context(client);
        wp_security_context_v1_set_sandbox_engine(object, "org.flatpak");
        wp_security_context_v1_set_app_id(object, application);
        wp_security_context_v1_set_instance_id(object, "1");
        wp_security_context_v1_commit(object);
        client.sync();
        listening.reset();
        closing.reset();
    }
    bool answers() const
    {
        wl_display *display = wl_display_connect(path.c_str());
        if (!display) {
            return false;
        }
        wl_display_disconnect(display);
        return true;
    }

    std::string path;
    kdp::UniqueFd listening;
    kdp::UniqueFd closing;
    kdp::UniqueFd alive;
};

void sandboxTest()
{
    const Allowed allowed("org_kde_plasma_window_management,org_kde_kwin_keystate");
    allowed.write("org.kernora.Panel", "X-KDE-Wayland-Interfaces=org_kde_plasma_window_management\n");
    allowed.write("org.kernora.Plain", "Icon=x\n");
    World world(false, "default", {}, 1.0f, bridge::shellRole);
    Sandbox plain(world, "plain");
    Sandbox panel(world, "panel");
    Sandbox unknown(world, "unknown");
    {
        Client maker(&world);
        CHECK(offered(maker, org_kde_plasma_window_management_interface) && offered(maker, org_kde_kwin_keystate_interface));
        plain.open(maker, "org.kernora.Plain");
        panel.open(maker, "org.kernora.Panel");
        unknown.open(maker, "org.kernora.Unknown");
    }
    world.clean();
    {
        for (const Sandbox *sandbox : {&plain, &unknown}) {
            Client program(&world, sandbox->path);
            CHECK(!offered(program, wp_security_context_manager_v1_interface));
            CHECK(!offered(program, org_kde_plasma_window_management_interface));
            CHECK(!offered(program, org_kde_kwin_keystate_interface));
            Window window(program);
            window.configure(program);
            Buffer picture(program, 42, 34, blueWord);
            picture.commit(window.surface);
            program.wait([&] { return world.engine.desktop().focused() != 0; });
        }
        Client program(&world, panel.path);
        CHECK(!offered(program, wp_security_context_manager_v1_interface));
        CHECK(offered(program, org_kde_plasma_window_management_interface));
        CHECK(!offered(program, org_kde_kwin_keystate_interface));
        panel.alive.reset();
        world.until([&] { return !panel.answers(); });
        program.sync();
        CHECK(plain.answers() && unknown.answers());
    }
    world.clean();
    {
        Client maker(&world);
        std::vector<std::unique_ptr<Sandbox>> many;
        for (int index = 0; index != 62; ++index) {
            many.push_back(std::make_unique<Sandbox>(world, std::to_string(index)));
            many.back()->open(maker, "org.kernora.Plain");
            CHECK(many.back()->answers());
        }
        Sandbox extra(world, "extra");
        extra.open(maker, "org.kernora.Plain");
        CHECK(!extra.answers());
        many.pop_back();
        world.until([&] {
            Sandbox next(world, "next" + std::to_string(world.connections++));
            next.open(maker, "org.kernora.Plain");
            return next.answers();
        });
    }
    world.clean();
    int count = 0;
    const auto refused = [&](uint32_t code, const wl_interface &source, auto act) {
        {
            Client client(&world);
            Sandbox sandbox(world, "refused" + std::to_string(++count));
            act(client, sandbox);
            world.until([&] { return client.dispatch() < 0; });
            const wl_interface *interface = nullptr;
            CHECK(wl_display_get_protocol_error(client.display, &interface, nullptr) == code && interface == &source);
        }
        world.clean();
    };
    refused(WP_SECURITY_CONTEXT_V1_ERROR_ALREADY_USED, wp_security_context_v1_interface, [](Client &client, Sandbox &sandbox) {
        auto *context = sandbox.context(client);
        wp_security_context_v1_set_sandbox_engine(context, "org.flatpak");
        wp_security_context_v1_set_app_id(context, "org.kernora.Plain");
        wp_security_context_v1_commit(context);
        client.sync();
        wp_security_context_v1_commit(context);
    });
    refused(WP_SECURITY_CONTEXT_V1_ERROR_ALREADY_USED, wp_security_context_v1_interface, [](Client &client, Sandbox &sandbox) {
        auto *context = sandbox.context(client);
        wp_security_context_v1_set_sandbox_engine(context, "org.flatpak");
        wp_security_context_v1_set_app_id(context, "org.kernora.Plain");
        wp_security_context_v1_commit(context);
        client.sync();
        wp_security_context_v1_set_instance_id(context, "1");
    });
    refused(WP_SECURITY_CONTEXT_V1_ERROR_ALREADY_SET, wp_security_context_v1_interface, [](Client &client, Sandbox &sandbox) {
        auto *context = sandbox.context(client);
        wp_security_context_v1_set_app_id(context, "org.kernora.Plain");
        client.sync();
        wp_security_context_v1_set_app_id(context, "org.kernora.Panel");
    });
    for (const std::string &name : {std::string(), std::string("../org.kernora.Panel"), std::string(256, 'a')}) {
        refused(WP_SECURITY_CONTEXT_V1_ERROR_INVALID_METADATA, wp_security_context_v1_interface, [&](Client &client, Sandbox &sandbox) {
            wp_security_context_v1_set_app_id(sandbox.context(client), name.c_str());
        });
    }
    refused(WP_SECURITY_CONTEXT_V1_ERROR_INVALID_METADATA, wp_security_context_v1_interface, [](Client &client, Sandbox &sandbox) {
        auto *context = sandbox.context(client);
        wp_security_context_v1_set_app_id(context, "org.kernora.Plain");
        wp_security_context_v1_commit(context);
    });
    refused(WP_SECURITY_CONTEXT_V1_ERROR_INVALID_METADATA, wp_security_context_v1_interface, [](Client &client, Sandbox &sandbox) {
        auto *context = sandbox.context(client);
        wp_security_context_v1_set_sandbox_engine(context, "org.flatpak");
        wp_security_context_v1_commit(context);
    });
    refused(WP_SECURITY_CONTEXT_MANAGER_V1_ERROR_INVALID_LISTEN_FD, wp_security_context_manager_v1_interface, [](Client &client, Sandbox &sandbox) {
        sandbox.listening.reset(sandbox.closing.release());
        sandbox.closing.reset(fcntl(sandbox.listening.get(), F_DUPFD_CLOEXEC, 0));
        sandbox.context(client);
    });
    refused(WP_SECURITY_CONTEXT_MANAGER_V1_ERROR_INVALID_LISTEN_FD, wp_security_context_manager_v1_interface, [](Client &client, Sandbox &sandbox) {
        sandbox.listening.reset(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
        sandbox.context(client);
    });
}
