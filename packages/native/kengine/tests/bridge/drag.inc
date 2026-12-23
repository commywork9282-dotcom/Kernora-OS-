// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct DragEvents {
    explicit DragEvents(Client &owner)
        : client(owner)
        , device(client.keep(wl_data_device_manager_get_data_device(client.dataManager, client.seat)))
    {
        static const wl_data_device_listener listener{
            .data_offer = [](void *context, wl_data_device *, wl_data_offer *created) {
                auto &deviceOwner = *static_cast<DragEvents *>(context);
                deviceOwner.client.keep(created);
                static const wl_data_offer_listener events{
                    .offer = [](void *data, wl_data_offer *, const char *type) {
                        auto &self = *static_cast<DragEvents *>(data);
                        self.mime = type;
                    },
                    .source_actions = [](void *data, wl_data_offer *, uint32_t mask) {
                        static_cast<DragEvents *>(data)->actions = mask;
                    },
                    .action = [](void *data, wl_data_offer *, uint32_t selected) {
                        auto &participant = *static_cast<DragEvents *>(data);
                        participant.action = selected;
                        ++participant.actionEvents;
                    },
                };
                wl_data_offer_add_listener(created, &events, context);
            },
            .enter = [](void *data, wl_data_device *, uint32_t stamp, wl_surface *surface, wl_fixed_t across, wl_fixed_t along, wl_data_offer *entered) {
                auto &self = *static_cast<DragEvents *>(data);
                self.under = surface;
                self.offer = entered;
                self.serial = stamp;
                self.x = wl_fixed_to_double(across);
                self.y = wl_fixed_to_double(along);
                ++self.enters;
            },
            .leave = [](void *data, wl_data_device *) {
                auto &self = *static_cast<DragEvents *>(data);
                self.under = nullptr;
                ++self.leaves;
            },
            .motion = [](void *data, wl_data_device *, uint32_t, wl_fixed_t across, wl_fixed_t along) {
                auto &self = *static_cast<DragEvents *>(data);
                self.x = wl_fixed_to_double(across);
                self.y = wl_fixed_to_double(along);
                ++self.motions;
            },
            .drop = [](void *data, wl_data_device *) { ++static_cast<DragEvents *>(data)->drops; },
            .selection = [](void *data, wl_data_device *, wl_data_offer *selected) {
                static_cast<DragEvents *>(data)->selection = selected;
            },
        };
        wl_data_device_add_listener(device, &listener, this);
    }

    wl_data_source *makeSource(uint32_t mask, bool setActions = true)
    {
        auto *source = client.keep(wl_data_device_manager_create_data_source(client.dataManager));
        static const wl_data_source_listener callbacks{
            .target = [](void *, wl_data_source *, const char *) {},
            .send = [](void *data, wl_data_source *, const char *type, int32_t fd) {
                CHECK(std::string_view(type) == textType);
                auto &participant = *static_cast<DragEvents *>(data);
                kdp::UniqueFd output(fd);
                if (participant.deferSend) {
                    CHECK(!participant.pipe);
                    participant.pipe = std::move(output);
                } else {
                    writeText(fd, "drag contents");
                }
            },
            .cancelled = [](void *data, wl_data_source *) { ++static_cast<DragEvents *>(data)->cancelled; },
            .dnd_drop_performed = [](void *data, wl_data_source *) { ++static_cast<DragEvents *>(data)->performed; },
            .dnd_finished = [](void *data, wl_data_source *) { ++static_cast<DragEvents *>(data)->finished; },
            .action = [](void *data, wl_data_source *, uint32_t selected) { static_cast<DragEvents *>(data)->chosen = selected; },
        };
        wl_data_source_add_listener(source, &callbacks, this);
        wl_data_source_offer(source, textType);
        if (setActions) {
            wl_data_source_set_actions(source, mask);
        }
        return source;
    }
    void choose(uint32_t preferred)
    {
        CHECK(offer && serial && mime == textType);
        wl_data_offer_accept(offer, serial, textType);
        wl_data_offer_set_actions(offer, preferred == 4 ? 7 : 3, preferred);
    }

    Client &client;
    wl_data_device *device;
    wl_surface *under = nullptr;
    wl_data_offer *offer = nullptr;
    wl_data_offer *selection = nullptr;
    std::string mime;
    double x = 0;
    double y = 0;
    uint32_t serial = 0;
    uint32_t actions = 0;
    uint32_t action = 0;
    int actionEvents = 0;
    uint32_t chosen = 0;
    int enters = 0;
    int leaves = 0;
    int motions = 0;
    int drops = 0;
    int cancelled = 0;
    int performed = 0;
    int finished = 0;
    bool deferSend = false;
    kdp::UniqueFd pipe;
};

void expectProtocolError(Client &client, const wl_interface &expected, uint32_t code)
{
    client.world->until([&] { return client.dispatch() < 0; });
    const wl_interface *interface = nullptr;
    uint32_t id = 0;
    const auto actual = wl_display_get_protocol_error(client.display, &interface, &id);
    CHECK(wl_display_get_error(client.display) == EPROTO && actual == code && id && interface == &expected);
}

void dragTest(std::string_view mode)
{
    Directory themeDir;
    const auto images = std::filesystem::path(themeDir.path) / "hands/cursors";
    std::filesystem::create_directories(images);
    constexpr uint32_t arrow = 9;
    constexpr uint32_t forbidden = 5;
    constexpr uint32_t copying = 6;
    constexpr uint32_t moving = 7;
    constexpr uint32_t holding = 8;
    for (const auto &[name, side] : {std::pair{"left_ptr", arrow}, {"forbidden", forbidden}, {"dnd-copy", copying}, {"dnd-move", moving}, {"closedhand", holding}}) {
        cursorFile(images / name, {{24, side, 100, greenWord}});
    }
    CHECK(setenv("XCURSOR_PATH", themeDir.path.c_str(), 1) == 0);
    World world(false, "hands");
    auto first = std::make_unique<Client>(&world);
    Window origin(*first);
    Input input(*first);
    DragEvents from(*first);
    origin.configure(*first);
    Buffer wide(*first, 70, 60, redWord);
    wide.commit(origin.surface);
    first->wait([&] { return input.focus == origin.surface; });
    world.engine.desktop().setPlace(world.engine.desktop().focused(), {4, 15});
    const auto start = world.focused();

    if (mode == "toplevel-duplicate" || mode == "toplevel-attached" || mode == "toplevel-ongoing") {
        CHECK(first->toplevelDrag);
        auto *source = from.makeSource(1);
        auto *drag = first->keep(xdg_toplevel_drag_manager_v1_get_xdg_toplevel_drag(first->toplevelDrag, source));
        if (mode == "toplevel-duplicate") {
            first->keep(xdg_toplevel_drag_manager_v1_get_xdg_toplevel_drag(first->toplevelDrag, source));
            expectProtocolError(*first, xdg_toplevel_drag_manager_v1_interface, XDG_TOPLEVEL_DRAG_MANAGER_V1_ERROR_INVALID_SOURCE);
        } else if (mode == "toplevel-attached") {
            xdg_toplevel_drag_v1_attach(drag, origin.toplevel, 0, 0);
            xdg_toplevel_drag_v1_attach(drag, origin.toplevel, 0, 0);
            expectProtocolError(*first, xdg_toplevel_drag_v1_interface, XDG_TOPLEVEL_DRAG_V1_ERROR_TOPLEVEL_ATTACHED);
        } else {
            wl_proxy_marshal_flags(reinterpret_cast<wl_proxy *>(drag), XDG_TOPLEVEL_DRAG_V1_DESTROY, nullptr,
                                   xdg_toplevel_drag_v1_get_version(drag), 0);
            expectProtocolError(*first, xdg_toplevel_drag_v1_interface, XDG_TOPLEVEL_DRAG_V1_ERROR_ONGOING_DRAG);
        }
        return;
    }

    if (mode == "source-mask" || mode == "source-repeat") {
        auto *source = from.makeSource(mode == "source-mask" ? 8 : 1);
        if (mode == "source-repeat") {
            wl_data_source_set_actions(source, 1);
        }
        expectProtocolError(*first, wl_data_source_interface, mode == "source-mask" ? WL_DATA_SOURCE_ERROR_INVALID_ACTION_MASK : WL_DATA_SOURCE_ERROR_INVALID_SOURCE);
        return;
    }
    if (mode == "reused" || mode == "clipboard-finish" || mode == "clipboard-actions" || mode == "icon-role" || mode == "source-selection") {
        world.aim(start.x + 5, start.y + 5);
        world.screen.input().pointerButton(world.now, BTN_LEFT, true);
        first->wait([&] { return input.buttons.size() == 1; });
        auto *source = from.makeSource(1, mode == "source-selection");
        if (mode == "icon-role") {
            wl_data_device_start_drag(from.device, source, origin.surface, origin.surface, input.buttonSerial);
            expectProtocolError(*first, wl_data_device_interface, WL_DATA_DEVICE_ERROR_ROLE);
        } else {
            wl_data_device_set_selection(from.device, source, input.buttonSerial);
            if (mode == "source-selection") {
                expectProtocolError(*first, wl_data_source_interface, WL_DATA_SOURCE_ERROR_INVALID_SOURCE);
            } else if (mode == "reused") {
                wl_data_device_start_drag(from.device, source, origin.surface, nullptr, input.buttonSerial);
                expectProtocolError(*first, wl_data_device_interface, WL_DATA_DEVICE_ERROR_USED_SOURCE);
            } else {
                first->wait([&] { return from.selection; });
                if (mode == "clipboard-actions") {
                    wl_data_offer_set_actions(from.selection, 1, 1);
                    expectProtocolError(*first, wl_data_offer_interface, WL_DATA_OFFER_ERROR_INVALID_OFFER);
                } else {
                    wl_data_offer_finish(from.selection);
                    expectProtocolError(*first, wl_data_offer_interface, WL_DATA_OFFER_ERROR_INVALID_FINISH);
                }
            }
        }
        return;
    }

    std::unique_ptr<Client> second;
    std::unique_ptr<Window> destination;
    std::unique_ptr<Buffer> small;
    std::unique_ptr<DragEvents> other;
    kengine::Rect target = start;
    if (mode != "same") {
        second = std::make_unique<Client>(&world);
        destination = std::make_unique<Window>(*second);
        other = std::make_unique<DragEvents>(*second);
        destination->configure(*second);
        if (mode == "cross") {
            xdg_surface_set_window_geometry(destination->shell, 4, 3, 36, 30);
        }
        small = std::make_unique<Buffer>(*second, 42, 34, blueWord);
        small->commit(destination->surface);
        second->wait([&] { return destination->state(XDG_TOPLEVEL_STATE_ACTIVATED); });
        world.engine.desktop().setPlace(world.engine.desktop().focused(), {94, 15});
        target = world.focused();
    }
    const bool touch = mode == "touch";
    const auto moveGrab = [&](float x, float y) {
        if (touch) {
            world.screen.input().touchMoved(world.now, 5, x / width, y / height);
        } else {
            world.aim(x, y);
        }
    };
    const auto release = [&] {
        if (touch) {
            world.screen.input().touchUp(world.now, 5);
        } else {
            world.screen.input().pointerButton(world.now, BTN_LEFT, false);
        }
    };
    if (touch) {
        input.bindTouch(*first);
        world.screen.input().touchDown(world.now, 5, (start.x + 5) / width, (start.y + 5) / height);
        first->wait([&] { return input.downs == 1; });
    } else {
        world.aim(start.x + 5, start.y + 5);
        world.screen.input().pointerButton(world.now, BTN_LEFT, true);
        first->wait([&] { return input.buttons.size() == 1; });
    }
    auto *source = mode == "null" ? nullptr : from.makeSource(7);
    xdg_toplevel_drag_v1 *toplevelDrag = nullptr;
    if (mode == "toplevel") {
        CHECK(first->toplevelDrag);
        toplevelDrag = first->keep(xdg_toplevel_drag_manager_v1_get_xdg_toplevel_drag(first->toplevelDrag, source));
    }
    auto *icon = mode == "icon" ? first->surface() : nullptr;
    wl_data_device_start_drag(from.device, source, origin.surface, icon, touch ? input.touchSerial : input.buttonSerial);
    first->wait([&] { return from.under == origin.surface; });
    CHECK(!input.under);
    const auto shows = [&](uint32_t side, const std::source_location &location = std::source_location::current()) {
        first->wait([&] { return cursorWidth(world) == (touch ? arrow : side); }, true, location);
    };
    shows(forbidden);
    if (!touch) {
        wl_pointer_set_cursor(input.pointer, input.enterSerial, nullptr, 0, 0);
        first->sync();
        CHECK(cursorWidth(world) == forbidden);
    }
    const int normalMotions = input.motions;
    const size_t normalButtons = touch ? 0 : 1;
    if (touch) {
        first->wait([&] { return input.cancels == 1; });
    }
    std::unique_ptr<Window> attached;
    std::unique_ptr<Buffer> attachedImage;
    kengine::WindowId attachedId = 0;
    if (toplevelDrag) {
        attached = std::make_unique<Window>(*first);
        xdg_toplevel_drag_v1_attach(toplevelDrag, attached->toplevel, 3, 4);
        attached->configure(*first);
        attachedImage = std::make_unique<Buffer>(*first, 25, 22, greenWord);
        attachedImage->commit(attached->surface);
        first->wait([&] { return input.focus == attached->surface; });
        attachedId = world.engine.desktop().focused();
    }
    if (icon) {
        Buffer picture(*first, 9, 8, greenWord);
        wl_surface_offset(icon, 15, 13);
        picture.commit(icon);
        first->wait([&] { return world.screen.pixel(int(start.x) + 22, int(start.y) + 20) == green; });
    }
    if (mode == "null") {
        CHECK(!from.offer);
        world.aim(target.x + 15, target.y + 15);
        first->wait([&] { return from.leaves == 1; });
        second->sync();
        CHECK(other->enters == 0);
        world.aim(start.x + 6, start.y + 6);
        first->wait([&] { return from.enters == 2; });
        world.screen.input().pointerButton(world.now, BTN_LEFT, false);
        first->wait([&] { return from.drops == 1 && from.leaves == 2; });
        CHECK(input.buttons.size() == 1);
        return;
    }

    DragEvents &to = other ? *other : from;
    Client &receiver = second ? *second : *first;
    if (other) {
        moveGrab(target.x + 10, target.y + 10);
        receiver.wait([&] { return to.under == destination->surface; });
        first->wait([&] { return from.leaves == 1; });
        CHECK(to.x == (mode == "cross" ? 14 : 10) && to.y == (mode == "cross" ? 13 : 10));
    } else {
        CHECK(to.under == origin.surface);
    }
    CHECK(to.actions == 7 && to.mime == textType);
    shows(forbidden);
    if (mode == "finish" || mode == "actions" || mode == "preferred") {
        if (mode == "finish") {
            to.choose(1);
            receiver.wait([&] { return to.action == 1; });
            wl_data_offer_finish(to.offer);
        } else {
            wl_data_offer_set_actions(to.offer, mode == "actions" ? 8 : 3, 3);
        }
        const uint32_t code = mode == "finish" ? WL_DATA_OFFER_ERROR_INVALID_FINISH
            : mode == "actions" ? WL_DATA_OFFER_ERROR_INVALID_ACTION_MASK : WL_DATA_OFFER_ERROR_INVALID_ACTION;
        expectProtocolError(receiver, wl_data_offer_interface, code);
        return;
    }
    if (mode == "no-match") {
        wl_data_offer_accept(to.offer, to.serial, textType);
        wl_data_offer_set_actions(to.offer, 0, 0);
        receiver.wait([&] { return to.actionEvents == 1; });
        CHECK(!to.action);
        shows(holding);
        release();
        first->wait([&] { return from.cancelled == 1; });
        receiver.wait([&] { return to.leaves == 1; });
        CHECK(!to.drops);
        return;
    }
    const uint32_t action = mode == "ask" || mode == "ask-invalid" ? 4 : mode == "modifiers" ? 2 : 1;
    to.choose(action);
    receiver.wait([&] { return to.action == action; });
    first->wait([&] { return from.chosen == action; });
    shows(action == 4 ? holding : action == 2 ? moving : copying);
    if (mode == "modifiers") {
        world.screen.input().keyChanged(world.now, KEY_LEFTCTRL, true);
        receiver.wait([&] { return to.action == 1; });
        shows(copying);
        world.screen.input().keyChanged(world.now, KEY_LEFTCTRL, false);
        receiver.wait([&] { return to.action == 2; });
        to.choose(1);
        receiver.wait([&] { return to.action == 1; });
        world.screen.input().keyChanged(world.now, KEY_LEFTSHIFT, true);
        receiver.wait([&] { return to.action == 2; });
        world.screen.input().keyChanged(world.now, KEY_LEFTSHIFT, false);
        receiver.wait([&] { return to.action == 1; });
        const int before = to.enters;
        moveGrab(84, 5);
        receiver.wait([&] { return !to.under; });
        shows(holding);
        moveGrab(target.x + 10, target.y + 10);
        receiver.wait([&] { return to.enters == before + 1; });
        shows(forbidden);
        to.choose(1);
        receiver.wait([&] { return to.action == 1; });
        shows(copying);
        wl_data_offer_accept(to.offer, to.serial, nullptr);
        receiver.sync();
        shows(forbidden);
        to.choose(1);
        receiver.sync();
        shows(copying);
        moveGrab(target.x + 11, target.y + 11);
    }
    moveGrab(target.x + 13, target.y + 13);
    receiver.wait([&] { return to.motions > 0; });
    CHECK(to.x == (mode == "cross" ? 17 : 13) && to.y == (mode == "cross" ? 16 : 13));
    first->sync();
    CHECK(input.motions == normalMotions && input.buttons.size() == normalButtons);
    if (toplevelDrag) {
        const auto place = *world.engine.desktop().place(attachedId);
        CHECK(world.engine.desktop().focused() != attachedId);
        CHECK(place.x == target.x + 10 && place.y == target.y + 9);
        CHECK(from.enters == 1 && to.under == destination->surface);
    }
    if (icon) {
        first->wait([&] { return world.screen.pixel(int(target.x) + 30, int(target.y) + 28) == green; });
    }
    if (mode == "source-gone") {
        first.reset();
        receiver.wait([&] { return to.leaves == 1; });
        world.screen.input().pointerButton(world.now, BTN_LEFT, false);
        receiver.sync();
        CHECK(to.drops == 0);
        return;
    }
    if (mode == "escape" || mode == "target-gone") {
        if (mode == "escape") {
            world.screen.input().keyChanged(world.now, KEY_ESC, true);
            world.screen.input().keyChanged(world.now, KEY_ESC, false);
            first->wait([&] { return from.cancelled == 1; });
            receiver.wait([&] { return to.leaves == 1; });
        } else {
            second.reset();
            world.until([&] { return world.engine.server().clients() == 2; });
            world.aim(3, 3);
            release();
            first->wait([&] { return from.cancelled == 1; });
        }
        CHECK(!from.finished);
        return;
    }
    release();
    CHECK(!toplevelDrag || world.engine.desktop().focused() == attachedId);
    receiver.wait([&] { return to.drops == 1 && to.under == nullptr; });
    first->wait([&] { return from.performed == 1; });
    if (mode == "ask-invalid") {
        wl_data_offer_set_actions(to.offer, 7, 4);
        expectProtocolError(receiver, wl_data_offer_interface, WL_DATA_OFFER_ERROR_INVALID_ACTION);
        first->wait([&] { return from.cancelled == 1; });
        return;
    }
    if (mode == "target-unmapped") {
        wl_surface_attach(destination->surface, nullptr, 0, 0);
        wl_surface_commit(destination->surface);
        receiver.sync();
        first->wait([&] { return from.cancelled == 1; });
        CHECK(!from.finished);
        return;
    }
    if (mode == "ask") {
        wl_data_offer_set_actions(to.offer, 3, 2);
    }
    Transfer transfer;
    wl_data_offer_receive(to.offer, textType, transfer.writeEnd.get());
    transfer.writeEnd = {};
    world.until([&] {
        CHECK(first->dispatch() >= 0);
        if (second) {
            CHECK(second->dispatch() >= 0);
        }
        return transfer.done("drag contents");
    });
    wl_data_offer_finish(to.offer);
    receiver.sync();
    first->wait([&] { return from.finished == 1; });
    if (mode == "finished-offer") {
        wl_data_offer_accept(to.offer, to.serial, textType);
        expectProtocolError(receiver, wl_data_offer_interface, WL_DATA_OFFER_ERROR_INVALID_OFFER);
        return;
    }
    CHECK(!from.cancelled && from.chosen == (mode == "ask" ? 2u : 1u) && input.buttons.size() == normalButtons);
    if (touch) {
        CHECK(input.ups == 0 && input.touchMoves == 0);
    }
    if (toplevelDrag) {
        xdg_toplevel_drag_v1_destroy(toplevelDrag);
        first->forget(toplevelDrag);
        first->sync();
    }
    if (icon) {
        first->wait([&] { return world.screen.pixel(int(target.x) + 30, int(target.y) + 28) == blue; });
    }
}
