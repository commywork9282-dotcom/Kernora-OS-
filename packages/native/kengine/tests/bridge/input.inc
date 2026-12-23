// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Input {
    explicit Input(Client &client)
        : pointer(client.keep(wl_seat_get_pointer(client.seat)))
        , keyboard(client.keep(wl_seat_get_keyboard(client.seat)))
    {
        static const wl_seat_listener seatListener{
            [](void *user, wl_seat *, uint32_t caps) { static_cast<Input *>(user)->capabilities = caps; },
            [](void *, wl_seat *, const char *) {},
        };
        wl_seat_add_listener(client.seat, &seatListener, this);
        static const wl_pointer_listener pointerListener{
            .enter = [](void *user, wl_pointer *, uint32_t stamp, wl_surface *surface, wl_fixed_t sx, wl_fixed_t sy) {
                auto &self = *static_cast<Input *>(user);
                self.under = surface;
                self.enterSerial = stamp;
                self.x = sx;
                self.y = sy;
            },
            .leave = [](void *user, wl_pointer *, uint32_t, wl_surface *) { static_cast<Input *>(user)->under = nullptr; },
            .motion = [](void *user, wl_pointer *, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
                auto &self = *static_cast<Input *>(user);
                ++self.motions;
                self.x = sx;
                self.y = sy;
            },
            .button = [](void *user, wl_pointer *, uint32_t stamp, uint32_t, uint32_t button, uint32_t state) {
                auto &self = *static_cast<Input *>(user);
                self.buttonCodes.push_back(button);
                self.buttons.push_back(state);
                self.buttonSerial = stamp;
            },
            .axis = [](void *user, wl_pointer *, uint32_t, uint32_t axis, wl_fixed_t amount) {
                CHECK(axis < 2);
                auto &self = *static_cast<Input *>(user);
                self.axisOrder.emplace_back(axis, 2);
                self.wheelAmount[axis] = amount;
            },
            .frame = [](void *user, wl_pointer *) { ++static_cast<Input *>(user)->pointerFrames; },
            .axis_source = [](void *user, wl_pointer *, uint32_t source) { static_cast<Input *>(user)->wheelSource = source; },
            .axis_stop = [](void *, wl_pointer *, uint32_t, uint32_t) {},
            .axis_discrete = [](void *, wl_pointer *, uint32_t, int32_t) { CHECK(false); },
            .axis_value120 = [](void *user, wl_pointer *, uint32_t axis, int32_t steps) {
                CHECK(axis < 2);
                auto &self = *static_cast<Input *>(user);
                self.axisOrder.emplace_back(axis, 0);
                self.wheel[axis] = steps;
            },
            .axis_relative_direction = [](void *user, wl_pointer *, uint32_t axis, uint32_t direction) {
                CHECK(axis < 2);
                auto &self = *static_cast<Input *>(user);
                self.axisOrder.emplace_back(axis, 1);
                self.wheelDirection[axis] = direction;
            },
        };
        wl_pointer_add_listener(pointer, &pointerListener, this);
        static const wl_keyboard_listener keyboardListener{
            .keymap = [](void *user, wl_keyboard *, uint32_t format, int fd, uint32_t size) {
                kdp::UniqueFd file(fd);
                std::array<char, 10> first{};
                CHECK(format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && size > first.size());
                CHECK(pread(file.get(), first.data(), first.size(), 0) == static_cast<ssize_t>(first.size()));
                CHECK(std::string_view(first.data(), first.size()) == "xkb_keymap");
                static_cast<Input *>(user)->keymap = true;
            },
            .enter = [](void *user, wl_keyboard *, uint32_t stamp, wl_surface *surface, wl_array *) {
                auto &self = *static_cast<Input *>(user);
                self.focus = surface;
                self.keySerial = stamp;
            },
            .leave = [](void *user, wl_keyboard *, uint32_t, wl_surface *) { static_cast<Input *>(user)->focus = nullptr; },
            .key = [](void *user, wl_keyboard *, uint32_t stamp, uint32_t, uint32_t key, uint32_t state) {
                auto &self = *static_cast<Input *>(user);
                self.keys.emplace_back(key, state);
                self.keySerial = stamp;
            },
            .modifiers = [](void *user, wl_keyboard *, uint32_t, uint32_t depressed, uint32_t, uint32_t, uint32_t) {
                static_cast<Input *>(user)->modifiers = depressed;
            },
            .repeat_info = [](void *user, wl_keyboard *, int32_t keysPerSecond, int32_t delayMs) {
                auto &self = *static_cast<Input *>(user);
                self.rate = keysPerSecond;
                self.delay = delayMs;
            },
        };
        wl_keyboard_add_listener(keyboard, &keyboardListener, this);
    }

    void bindTouch(Client &client)
    {
        touch = client.keep(wl_seat_get_touch(client.seat));
        static const wl_touch_listener listener{
            .down = [](void *user, wl_touch *, uint32_t serial, uint32_t, wl_surface *surface, int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
                auto &self = *static_cast<Input *>(user);
                self.touched = surface;
                self.touchSerial = serial;
                self.touchId = id;
                self.touchX = sx;
                self.touchY = sy;
                ++self.downs;
            },
            .up = [](void *user, wl_touch *, uint32_t, uint32_t, int32_t id) {
                auto &self = *static_cast<Input *>(user);
                CHECK(id == self.touchId);
                ++self.ups;
            },
            .motion = [](void *user, wl_touch *, uint32_t, int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
                auto &self = *static_cast<Input *>(user);
                CHECK(id == self.touchId);
                self.touchX = sx;
                self.touchY = sy;
                ++self.touchMoves;
            },
            .frame = [](void *user, wl_touch *) { ++static_cast<Input *>(user)->touchFrames; },
            .cancel = [](void *user, wl_touch *) { ++static_cast<Input *>(user)->cancels; },
            .shape = [](void *, wl_touch *, int32_t, wl_fixed_t, wl_fixed_t) {},
            .orientation = [](void *, wl_touch *, int32_t, wl_fixed_t) {},
        };
        wl_touch_add_listener(touch, &listener, this);
        client.sync();
    }

    wl_pointer *pointer;
    wl_keyboard *keyboard;
    wl_touch *touch = nullptr;
    wl_surface *under = nullptr;
    wl_surface *focus = nullptr;
    wl_surface *touched = nullptr;
    uint32_t capabilities = 0;
    uint32_t enterSerial = 0;
    uint32_t keySerial = 0;
    uint32_t buttonSerial = 0;
    uint32_t touchSerial = 0;
    uint32_t modifiers = 0;
    uint32_t wheelSource = UINT32_MAX;
    wl_fixed_t x = 0;
    wl_fixed_t y = 0;
    wl_fixed_t touchX = 0;
    wl_fixed_t touchY = 0;
    std::array<wl_fixed_t, 2> wheelAmount{};
    std::array<uint32_t, 2> wheelDirection{UINT32_MAX, UINT32_MAX};
    std::vector<std::pair<uint32_t, int>> axisOrder;
    int32_t touchId = -1;
    int32_t rate = 0;
    int32_t delay = 0;
    std::array<int32_t, 2> wheel{};
    int pointerFrames = 0;
    int motions = 0;
    int downs = 0;
    int ups = 0;
    int touchMoves = 0;
    int touchFrames = 0;
    int cancels = 0;
    bool keymap = false;
    std::vector<std::pair<uint32_t, uint32_t>> keys;
    std::vector<uint32_t> buttons;
    std::vector<uint32_t> buttonCodes;
};

xdg_positioner *positioner(Client &client, int x = 5, int y = 6, int edge = 12)
{
    auto *pos = client.keep(xdg_wm_base_create_positioner(client.shell));
    xdg_positioner_set_size(pos, edge, edge);
    xdg_positioner_set_anchor_rect(pos, x, y, 1, 1);
    xdg_positioner_set_anchor(pos, XDG_POSITIONER_ANCHOR_TOP_LEFT);
    xdg_positioner_set_gravity(pos, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
    return pos;
}

struct Popup {
    Popup(Client &client, Window &parent, xdg_positioner *pos)
        : window(client, false)
        , proxy(client.keep(xdg_surface_get_popup(window.shell, parent.shell, pos)))
    {
        static const xdg_popup_listener listener{
            .configure = [](void *user, xdg_popup *, int32_t x, int32_t y, int32_t w, int32_t h) {
                auto &self = *static_cast<Popup *>(user);
                self.rectangle = {x, y, w, h};
            },
            .popup_done = [](void *user, xdg_popup *) { ++static_cast<Popup *>(user)->done; },
            .repositioned = [](void *user, xdg_popup *, uint32_t reply) { static_cast<Popup *>(user)->token = reply; },
        };
        xdg_popup_add_listener(proxy, &listener, this);
    }
    Window window;
    xdg_popup *proxy;
    std::array<int32_t, 4> rectangle{};
    int done = 0;
    uint32_t token = 0;
};

void inputAndPopups(World &world)
{
    Client client(&world);
    Window window(client);
    Input input(client);
    window.configure(client);
    Buffer base(client, 70, 56, redWord);
    painted(client, window.surface, base);
    client.wait([&] { return input.focus == window.surface && input.keymap && input.rate == 25 && input.delay == 600; });
    CHECK((input.capabilities & (WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD)) ==
          (WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD));
    const auto area = world.focused();
    const int x = static_cast<int32_t>(area.x);
    const int y = static_cast<int32_t>(area.y);
    world.aim(x + 4, y + 5);
    client.wait([&] { return input.under == window.surface && input.pointerFrames != 0; });
    CHECK(input.x == wl_fixed_from_int(4) && input.y == wl_fixed_from_int(5));
    world.aim(x + 6, y + 7);
    client.wait([&] { return input.motions > 0 && input.x == wl_fixed_from_int(6); });

    const int pointerFrames = input.pointerFrames;
    world.screen.input().pointerAxis(world.now, false, 3.5f, 60, kengine::AxisSource::Wheel);
    static_cast<kengine::SeatActivity &>(world.engine).invertedPointerAxis(
        world.now, true, -1.75f, -30, static_cast<uint32_t>(kengine::AxisSource::Wheel));
    client.wait([&] { return input.wheel[0] && input.wheel[1] && input.pointerFrames > pointerFrames; });
    CHECK(input.wheel == std::array<int32_t, 2>{60, -30});
    CHECK(input.wheelAmount == std::array<wl_fixed_t, 2>{wl_fixed_from_double(3.5), wl_fixed_from_double(-1.75)});
    CHECK(input.wheelDirection == std::array<uint32_t, 2>{
        WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL, WL_POINTER_AXIS_RELATIVE_DIRECTION_INVERTED});
    CHECK(input.axisOrder == std::vector<std::pair<uint32_t, int>>{{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}});
    CHECK(input.wheelSource == WL_POINTER_AXIS_SOURCE_WHEEL);

    for (uint32_t button = BTN_MOUSE; button < BTN_JOYSTICK; ++button) {
        world.screen.input().pointerButton(world.now, button, true);
        world.screen.input().pointerButton(world.now, button, false);
    }
    client.wait([&] { return input.buttons.size() >= 2 * (BTN_JOYSTICK - BTN_MOUSE); });
    CHECK(input.buttons.size() == 2 * (BTN_JOYSTICK - BTN_MOUSE));
    for (uint32_t button = BTN_MOUSE; button < BTN_JOYSTICK; ++button) {
        const auto index = 2 * (button - BTN_MOUSE);
        CHECK(input.buttonCodes[index] == button && input.buttonCodes[index + 1] == button);
        CHECK(input.buttons[index] == WL_POINTER_BUTTON_STATE_PRESSED);
        CHECK(input.buttons[index + 1] == WL_POINTER_BUTTON_STATE_RELEASED);
    }
    input.buttons.clear();
    input.buttonCodes.clear();

    world.screen.input().keyChanged(world.now, KEY_LEFTSHIFT, true);
    client.wait([&] { return input.modifiers != 0; });
    world.screen.input().keyChanged(world.now, KEY_A, true);
    world.screen.input().keyChanged(world.now, KEY_A, false);
    world.screen.input().keyChanged(world.now, KEY_LEFTSHIFT, false);
    client.wait([&] { return input.keys.size() == 4 && input.modifiers == 0; });
    CHECK(input.keys == std::vector<std::pair<uint32_t, uint32_t>>{{KEY_LEFTSHIFT, 1}, {KEY_A, 1}, {KEY_A, 0}, {KEY_LEFTSHIFT, 0}});

    auto *cursor = client.surface();
    Buffer cursorImage(client, 6, 6, greenWord);
    wl_pointer_set_cursor(input.pointer, input.enterSerial, cursor, 1, 2);
    painted(client, cursor, cursorImage);
    pixel(world, x + 5, y + 5, green);
    pixel(world, x + 4, y + 5, red);
    wl_pointer_set_cursor(input.pointer, input.enterSerial, nullptr, 0, 0);
    client.sync();

    world.screen.input().touchDown(world.now, 1, 0, 0);
    world.screen.input().touchUp(world.now, 1);
    client.wait([&] { return input.capabilities & WL_SEAT_CAPABILITY_TOUCH; });
    input.bindTouch(client);
    world.screen.input().touchDown(world.now, 5, float(x + 10) / width, float(y + 11) / height);
    client.wait([&] { return input.downs == 1 && input.touchFrames == 1; });
    CHECK(input.touched == window.surface && input.touchId == 5);
    CHECK(input.touchX == wl_fixed_from_int(10) && input.touchY == wl_fixed_from_int(11));
    world.screen.input().touchMoved(world.now, 5, float(x + 12) / width, float(y + 13) / height);
    client.wait([&] { return input.touchMoves == 1 && input.touchFrames == 2; });
    CHECK(input.touchX == wl_fixed_from_int(12) && input.touchY == wl_fixed_from_int(13));
    world.screen.input().touchUp(world.now, 5);
    client.wait([&] { return input.ups == 1 && input.touchFrames == 3; });
    world.screen.input().touchDown(world.now, 9, float(x + 10) / width, float(y + 11) / height);
    client.wait([&] { return input.downs == 2; });
    world.screen.input().touchCancelled();
    client.wait([&] { return input.cancels == 1; });

    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    client.wait([&] { return input.buttons.size() == 1; });
    CHECK(input.buttons.front() == WL_POINTER_BUTTON_STATE_PRESSED);
    Popup popup(client, window, positioner(client));
    xdg_popup_grab(popup.proxy, client.seat, input.buttonSerial);
    popup.window.configure(client);
    CHECK(popup.rectangle == std::array<int32_t, 4>{5, 6, 12, 12});
    Buffer popupImage(client, 12, 12, greenWord);
    painted(client, popup.window.surface, popupImage);
    client.wait([&] { return input.focus == popup.window.surface; });
    pixel(world, x + 11, y + 10, green);
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    client.wait([&] { return input.buttons.size() == 2; });
    CHECK(input.buttons.back() == WL_POINTER_BUTTON_STATE_RELEASED);

    xdg_popup_reposition(popup.proxy, positioner(client, 20, 15), 42);
    const int previous = popup.window.configures;
    client.wait([&] { return popup.token == 42 && popup.window.configures > previous; });
    CHECK(popup.rectangle == std::array<int32_t, 4>{20, 15, 12, 12});
    painted(client, popup.window.surface, popupImage);
    pixel(world, x + 11, y + 10, red);
    pixel(world, x + 22, y + 18, green);

    world.aim(x + 22, y + 18);
    world.screen.input().pointerButton(world.now, BTN_LEFT, true);
    client.wait([&] { return input.buttons.size() == 3; });
    Popup nested(client, popup.window, positioner(client, 2, 3, 5));
    xdg_popup_grab(nested.proxy, client.seat, input.buttonSerial);
    nested.window.configure(client);
    CHECK(nested.rectangle == std::array<int32_t, 4>{2, 3, 5, 5});
    Buffer nestedImage(client, 5, 5, blueWord);
    painted(client, nested.window.surface, nestedImage);
    pixel(world, x + 24, y + 20, blue);
    world.screen.input().pointerButton(world.now, BTN_LEFT, false);
    client.wait([&] { return input.buttons.size() == 4; });
    world.click(x + 50, y + 45);
    client.wait([&] { return popup.done == 1 && nested.done == 1 && input.focus == window.surface; });
    CHECK(input.buttons.size() == 4);
    CHECK(input.buttonCodes == std::vector<uint32_t>(4, BTN_LEFT));
    world.until([&] { return world.screen.pixel(x + 24, y + 20) == red; });
}
