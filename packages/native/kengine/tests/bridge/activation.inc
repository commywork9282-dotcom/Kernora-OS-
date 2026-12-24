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

struct Attention final : kengine::DeskWatcher {
    explicit Attention(World &testWorld)
        : world(testWorld)
    {
        world.engine.desktop().watch(*this);
    }
    ~Attention()
    {
        world.engine.desktop().unwatch(*this);
    }
    void windowChanged(kengine::WindowId window, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
    {
        states[window] = now.states;
    }
    void windowClosed(kengine::WindowId) override {}
    void stackChanged(const std::vector<kengine::WindowId> &) override {}
    void desktopShown(bool) override {}
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
    bool wanted(kengine::WindowId window)
    {
        return states.at(window) & kengine::DemandsAttention;
    }
    World &world;
    void rung(kengine::WindowId window) override
    {
        bells.push_back(window);
    }
    std::map<kengine::WindowId, uint32_t> states;
    std::vector<kengine::WindowId> bells;
};

struct TwoPrograms {
    TwoPrograms()
    {
        issuer.configure(first);
        wide.commit(issuer.surface);
        first.wait([&] { return input.focus == issuer.surface; });
        issuerId = world.engine.desktop().focused();
        const auto place = world.focused();
        world.aim(place.x + 5, place.y + 5);
        world.screen.input().pointerButton(world.now, BTN_LEFT, true);
        first.wait([&] { return input.buttons.size() == 1; });
        serial = input.buttonSerial;
        world.screen.input().pointerButton(world.now, BTN_LEFT, false);
        first.wait([&] { return input.buttons.size() == 2; });
    }
    void openTarget()
    {
        target.configure(second);
        small.commit(target.surface);
        second.wait([&] { return targetInput.focus == target.surface; });
        targetId = world.engine.desktop().focused();
        CHECK(targetId && targetId != issuerId);
    }
    void press()
    {
        world.screen.input().keyChanged(world.now, KEY_A, true);
        world.screen.input().keyChanged(world.now, KEY_A, false);
    }
    std::string ask(uint32_t with)
    {
        return activationToken(first, issuer.surface, with);
    }
    bool raises(const std::string &token)
    {
        world.engine.desktop().activate(targetId);
        return follows(token);
    }
    bool follows(const std::string &token)
    {
        CHECK(world.engine.desktop().focused() == targetId);
        xdg_activation_v1_activate(first.activation, token.c_str(), issuer.surface);
        first.answered();
        const bool raised = world.engine.desktop().focused() == issuerId;
        world.turn();
        CHECK(raised || (world.engine.desktop().focused() == targetId && attention.wanted(issuerId)));
        CHECK(!raised || !attention.wanted(issuerId));
        return raised;
    }

    World world;
    Attention attention{world};
    Client first{&world};
    Input input{first};
    Window issuer{first};
    Buffer wide{first, 98, 80, redWord};
    Client second{&world};
    Input targetInput{second};
    Window target{second};
    Buffer small{second, 42, 34, blueWord};
    uint32_t serial = 0;
    kengine::WindowId issuerId = 0;
    kengine::WindowId targetId = 0;
};

void activationTest()
{
    {
        TwoPrograms two;
        const auto older = two.ask(two.serial);
        const auto newer = two.ask(two.serial);
        CHECK(older != newer);
        two.openTarget();
        const auto unfocused = two.ask(two.serial);
        CHECK(unfocused != newer);
        CHECK(!two.follows(unfocused));
        CHECK(!two.follows(older));
        two.world.now += 3600000000000;
        CHECK(two.follows(newer));
        two.first.wait([&] { return two.input.focus == two.issuer.surface; });
    }
    {
        TwoPrograms two;
        const auto token = two.ask(two.serial);
        two.openTarget();
        two.press();
        CHECK(!two.follows(token));
    }
    {
        TwoPrograms two;
        const auto token = two.ask(0xffffffff);
        two.openTarget();
        two.press();
        CHECK(!two.follows(token));
    }
    {
        TwoPrograms two;
        xdg_toplevel_set_app_id(two.issuer.toplevel, "org.kernora.ActivationTest");
        wl_surface_commit(two.issuer.surface);
        const auto token = two.ask(two.serial);
        two.openTarget();
        CHECK(two.raises(token));
        CHECK(!two.raises(token));
    }
    {
        TwoPrograms two;
        two.openTarget();
        two.world.engine.desktop().activate(two.issuerId);
        const auto token = two.ask(0);
        xdg_activation_v1_activate(two.second.activation, token.c_str(), two.target.surface);
        two.second.answered();
        CHECK(two.world.engine.desktop().focused() == two.targetId);
        CHECK(!two.attention.wanted(two.targetId));
    }
    {
        TwoPrograms two;
        const auto token = two.ask(two.serial);
        xdg_activation_v1_activate(two.second.activation, token.c_str(), two.target.surface);
        two.openTarget();
        two.world.engine.desktop().activate(two.issuerId);
        Window more(two.first);
        xdg_activation_v1_activate(two.first.activation, "worthless", more.surface);
        more.configure(two.first);
        Buffer visible(two.first, 31, 27, blueWord);
        visible.commit(more.surface);
        two.first.wait([&] { return two.input.focus == more.surface; });
    }
    TwoPrograms two;
    auto *duplicate = two.first.keep(xdg_activation_v1_get_activation_token(two.first.activation));
    xdg_activation_token_v1_commit(duplicate);
    xdg_activation_token_v1_commit(duplicate);
    expectProtocolError(two.first, xdg_activation_token_v1_interface, XDG_ACTIVATION_TOKEN_V1_ERROR_ALREADY_USED);
}

void oldIdleTest()
{
    World world;
    Client client(&world);
    struct Heard {
        int idle = 0;
        int resumed = 0;
    } heard, later;
    static const org_kde_kwin_idle_timeout_listener listener{
        .idle = [](void *data, org_kde_kwin_idle_timeout *) { ++static_cast<Heard *>(data)->idle; },
        .resumed = [](void *data, org_kde_kwin_idle_timeout *) { ++static_cast<Heard *>(data)->resumed; },
    };
    auto *timeout = client.keep(org_kde_kwin_idle_get_idle_timeout(client.idle, client.seat, 40));
    org_kde_kwin_idle_timeout_add_listener(timeout, &listener, &heard);
    auto *patient = client.keep(org_kde_kwin_idle_get_idle_timeout(client.idle, client.seat, 600000));
    org_kde_kwin_idle_timeout_add_listener(patient, &listener, &later);
    client.wait([&] { return heard.idle == 1; });
    CHECK(heard.resumed == 0);
    world.aim(5, 5);
    client.wait([&] { return heard.resumed == 1; });
    client.wait([&] { return heard.idle == 2; });
    org_kde_kwin_idle_timeout_simulate_user_activity(patient);
    client.wait([&] { return heard.resumed == 2; });
    client.wait([&] { return heard.idle == 3; });
    CHECK(later.idle == 0 && later.resumed == 0);
}

void bellTest()
{
    TwoPrograms two;
    two.openTarget();
    const auto rings = [&](Client &client, wl_surface *surface, const std::vector<kengine::WindowId> &wanted) {
        two.attention.bells.clear();
        xdg_system_bell_v1_ring(client.bell, surface);
        client.answered();
        client.answered();
        return two.attention.bells == wanted;
    };
    CHECK(rings(two.first, two.issuer.surface, {two.issuerId}));
    CHECK(rings(two.second, two.target.surface, {two.targetId}));
    CHECK(rings(two.second, nullptr, {two.targetId}));
    CHECK(rings(two.first, nullptr, {}));
    two.world.engine.desktop().activate(two.issuerId);
    CHECK(rings(two.first, nullptr, {two.issuerId}));
    CHECK(rings(two.second, nullptr, {}));
    auto *loose = two.first.keep(wl_compositor_create_surface(two.first.compositor));
    CHECK(rings(two.first, loose, {}));
}

void trustedActivationTest()
{
    const Directory applications;
    CHECK(std::filesystem::create_directories(applications.path + "/applications"));
    CHECK(bool(std::ofstream(applications.path + "/applications/org.kernora.test.desktop")
        << "[Desktop Entry]\nName=Test\nExec=" << std::filesystem::read_symlink("/proc/self/exe").string()
        << "\nX-KDE-Wayland-Interfaces=org_kde_plasma_window_management\n"));
    CHECK(setenv("XDG_DATA_DIRS", applications.path.c_str(), 1) == 0);
    TwoPrograms two;
    two.openTarget();
    const auto token = two.ask(0);
    two.press();
    CHECK(two.follows(token));
}
