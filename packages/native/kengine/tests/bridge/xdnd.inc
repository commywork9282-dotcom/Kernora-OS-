// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct XdndPeer {
    explicit XdndPeer(World &world)
    {
        CHECK(setenv("XAUTHORITY", world.xAuthority.c_str(), 1) == 0);
        CHECK(setenv("XWAYLAND_NO_GLAMOR", "1", 1) == 0);
        connection = xcb_connect(world.xDisplay.c_str(), nullptr);
        CHECK(!xcb_connection_has_error(connection));
        auto *screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        root = screen->root;
        window = xcb_generate_id(connection);
        const uint32_t values[]{0x0030a060, XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE};
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, window, root, 0, 0, 46, 39, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                          XCB_COPY_FROM_PARENT, XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, values);
        const uint32_t version = 5;
        property(window, atom("XdndAware"), XCB_ATOM_ATOM, 32, 1, &version);
        const std::string_view title = "XDND test window";
        property(window, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, title.size(), title.data());
        xcb_map_window(connection, window);
        xcb_flush(connection);
    }
    ~XdndPeer()
    {
        xcb_disconnect(connection);
    }
    xcb_atom_t atom(std::string_view name)
    {
        auto [at, added] = known.try_emplace(std::string(name));
        if (added) {
            const auto cookie = xcb_intern_atom(connection, 0, name.size(), name.data());
            std::unique_ptr<xcb_intern_atom_reply_t, decltype(&free)> reply(xcb_intern_atom_reply(connection, cookie, nullptr), free);
            CHECK(reply && reply->atom);
            at->second = reply->atom;
        }
        return at->second;
    }
    void property(xcb_window_t target, xcb_atom_t property, xcb_atom_t type, uint8_t format, uint32_t count, const void *data)
    {
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, target, property, type, format, count, data);
        xcb_flush(connection);
    }
    auto read(xcb_window_t target, xcb_atom_t property, bool remove)
    {
        const auto request = xcb_get_property(connection, remove, target, property, XCB_ATOM_ANY, 0, 131072);
        return std::unique_ptr<xcb_get_property_reply_t, decltype(&free)>(xcb_get_property_reply(connection, request, nullptr), free);
    }
    void message(xcb_window_t target, xcb_atom_t type, const std::array<uint32_t, 5> &words)
    {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.window = target;
        event.type = type;
        event.format = 32;
        std::ranges::copy(words, event.data.data32);
        xcb_send_event(connection, 0, target, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&event));
        xcb_flush(connection);
    }
    template<class Event>
    std::optional<Event> event(uint8_t kind, auto matches)
    {
        for (;;) {
            std::unique_ptr<xcb_generic_event_t, decltype(&free)> raw(xcb_poll_for_event(connection), free);
            if (!raw) {
                return std::nullopt;
            }
            const auto &value = *reinterpret_cast<const Event *>(raw.get());
            if ((raw->response_type & 0x7f) == kind && matches(value)) {
                return value;
            }
        }
    }
    bool standsAt(int x, int y)
    {
        const std::unique_ptr<xcb_get_geometry_reply_t, decltype(&free)> place(
            xcb_get_geometry_reply(connection, xcb_get_geometry(connection, window), nullptr), free);
        return place && place->x == x && place->y == y;
    }
    xcb_window_t proxy()
    {
        const auto tree = xcb_query_tree(connection, root);
        std::unique_ptr<xcb_query_tree_reply_t, decltype(&free)> reply(xcb_query_tree_reply(connection, tree, nullptr), free);
        CHECK(reply);
        const auto *ids = xcb_query_tree_children(reply.get());
        for (size_t i = 0; i < reply->children_len; ++i) {
            const auto query = xcb_get_window_attributes(connection, ids[i]);
            std::unique_ptr<xcb_get_window_attributes_reply_t, decltype(&free)> state(xcb_get_window_attributes_reply(connection, query, nullptr), free);
            if (state && state->_class == XCB_WINDOW_CLASS_INPUT_ONLY && state->map_state == XCB_MAP_STATE_VIEWABLE) {
                const auto aware = read(ids[i], atom("XdndAware"), false);
                if (aware && aware->type == XCB_ATOM_ATOM) {
                    return ids[i];
                }
            }
        }
        return XCB_WINDOW_NONE;
    }
    xcb_connection_t *connection = nullptr;
    xcb_window_t root = 0;
    xcb_window_t window = 0;
    std::map<std::string, xcb_atom_t> known;
};

void sendXdndSelection(XdndPeer &x, const xcb_selection_request_event_t &request)
{
    xcb_selection_notify_event_t event{};
    event.response_type = XCB_SELECTION_NOTIFY;
    event.requestor = request.requestor;
    event.selection = request.selection;
    event.target = request.target;
    event.property = request.property;
    event.time = request.time;
    xcb_send_event(x.connection, 0, request.requestor, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&event));
    xcb_flush(x.connection);
}

void xdndTest(std::string_view mode)
{
    const bool outbound = mode == "to-x" || mode == "no-status" || mode == "no-finished";
    World world;
    Client wayland(&world);
    Input input(wayland);
    DragEvents data(wayland);
    Window native(wayland);
    native.configure(wayland);
    Buffer image(wayland, 55, 46, redWord);
    image.commit(native.surface);
    wayland.wait([&] { return input.focus == native.surface; });
    const auto nativeId = world.engine.desktop().focused();
    world.engine.desktop().setPlace(nativeId, {5, 20});
    XdndPeer x(world);
    world.until([&] { return world.engine.desktop().focused() && world.engine.desktop().focused() != nativeId; }, true, 5s);
    const auto xid = world.engine.desktop().focused();
    world.engine.desktop().setPlace(xid, {90, 20});
    world.until([&] { return x.standsAt(90, 20); }, true, 5s);
    const auto selection = x.atom("XdndSelection");
    const auto plain = x.atom(textType);
    const auto copy = x.atom("XdndActionCopy");
    const auto incr = x.atom("INCR");
    const auto transfer = x.atom("TEST_XDND_PAYLOAD");
    const uint32_t bytes = 155000;
    std::string payload(bytes, '\0');
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = ' ' + i % 92;
    }
    const auto pump = [&](const auto &condition, const std::source_location &location = std::source_location::current()) {
        world.until([&] {
            CHECK(wayland.dispatch() >= 0);
            return condition();
        }, true, 5s, location);
    };
    const auto mouse = [&](bool pressed) {
        world.screen.input().pointerButton(world.now, BTN_LEFT, pressed);
    };
    if (mode == "x-activation") {
        world.aim(16, 32);
        mouse(true);
        wayland.wait([&] { return input.buttons.size() == 1; });
        mouse(false);
        wayland.wait([&] { return input.buttons.size() == 2; });
        const auto token = activationToken(wayland, native.surface, input.buttonSerial);
        x.property(x.window, x.atom("_NET_STARTUP_ID"), x.atom("UTF8_STRING"), 8, token.size(), token.data());
        pump([&] { return world.engine.desktop().focused() == xid; });
        world.click(16, 32);
        wayland.wait([&] { return input.focus == native.surface; });
        constexpr std::string_view worthless = "worthless";
        x.property(x.window, x.atom("_NET_STARTUP_ID"), x.atom("UTF8_STRING"), 8, worthless.size(), worthless.data());
        pump([&] {
            const auto state = x.read(x.window, x.atom("_NET_WM_STATE"), false);
            if (!state || state->format != 32) {
                return false;
            }
            const auto values = std::span(static_cast<const xcb_atom_t *>(xcb_get_property_value(state.get())), state->value_len);
            return std::ranges::find(values, x.atom("_NET_WM_STATE_DEMANDS_ATTENTION")) != values.end();
        });
        CHECK(world.engine.desktop().focused() == nativeId);
        return;
    }
    if (mode == "x-to-x") {
        XdndPeer second(world);
        pump([&] {
            const auto focused = world.engine.desktop().focused();
            return focused && focused != xid && focused != nativeId;
        });
        world.engine.desktop().setPlace(world.engine.desktop().focused(), {45, 70});
        world.aim(100, 30);
        mouse(true);
        pump([&] {
            return x.event<xcb_button_press_event_t>(XCB_BUTTON_PRESS, [&](const auto &event) { return event.event == x.window; }).has_value();
        });
        x.property(x.window, x.atom("XdndTypeList"), XCB_ATOM_ATOM, 32, 1, &plain);
        xcb_set_selection_owner(x.connection, x.window, selection, XCB_CURRENT_TIME);
        xcb_flush(x.connection);
        second.message(x.window, x.atom("XdndStatus"), {second.window, 3, 0, 0, copy});
        pump([&] {
            return x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
                return event.type == x.atom("XdndStatus") && event.data.data32[0] == second.window;
            }).has_value();
        });
        world.aim(55, 82);
        wayland.sync();
        CHECK(x.proxy() == XCB_WINDOW_NONE);
        x.message(second.window, x.atom("XdndDrop"), {x.window, 0, XCB_CURRENT_TIME, 0, 0});
        mouse(false);
        pump([&] {
            return x.event<xcb_button_release_event_t>(XCB_BUTTON_RELEASE, [&](const auto &event) { return event.event == x.window; }).has_value();
        });
        pump([&] {
            return second.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
                return event.type == second.atom("XdndDrop") && event.data.data32[0] == x.window;
            }).has_value();
        });
        CHECK(!data.enters && !data.drops);
        return;
    }
    if (outbound) {
        world.aim(16, 32);
        mouse(true);
        wayland.wait([&] { return input.buttons.size() == 1; });
        data.deferSend = true;
        auto *source = data.makeSource(1);
        wl_data_device_start_drag(data.device, source, native.surface, nullptr, input.buttonSerial);
        wayland.wait([&] { return data.under == native.surface; });
        world.aim(101, 32);
        const xcb_atom_t enter = x.atom("XdndEnter");
        const xcb_atom_t position = x.atom("XdndPosition");
        std::optional<xcb_client_message_event_t> message;
        pump([&] {
            return (message = x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) { return event.type == enter; })).has_value();
        });
        const auto support = message->data.data32[0];
        CHECK(message->window == x.window && message->data.data32[1] >> 24 == 5);
        pump([&] {
            return x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) { return event.type == position; }).has_value();
        });
        if (mode == "no-status") {
            mouse(false);
            wayland.wait([&] { return data.cancelled == 1; });
            CHECK(!data.finished);
            return;
        }
        x.message(support, x.atom("XdndStatus"), {x.window, 3, 0, 0, copy});
        wayland.wait([&] { return data.chosen == 1; });
        mouse(false);
        const auto drop = x.atom("XdndDrop");
        pump([&] {
            return (message = x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) { return event.type == drop; })).has_value();
        });
        CHECK(message->data.data32[0] == support);
        if (mode == "no-finished") {
            world.until([&] { return wayland.dispatch() >= 0 && data.cancelled == 1; }, true, 12s);
            CHECK(data.performed == 1 && !data.finished);
            return;
        }
        xcb_convert_selection(x.connection, x.window, selection, plain, transfer, message->data.data32[2]);
        xcb_flush(x.connection);
        wayland.wait([&] { return static_cast<bool>(data.pipe); });
        CHECK(fcntl(data.pipe.get(), F_SETFL, O_NONBLOCK) == 0);
        size_t offset = 0;
        const auto writePart = [&] {
            if (data.pipe) {
                const auto count = write(data.pipe.get(), payload.data() + offset, payload.size() - offset);
                CHECK(count > 0 || (count < 0 && errno == EAGAIN));
                if (count > 0) {
                    offset += count;
                    if (offset == payload.size()) {
                        data.pipe = {};
                    }
                }
            }
        };
        pump([&] {
            writePart();
            return x.event<xcb_selection_notify_event_t>(XCB_SELECTION_NOTIFY, [&](const auto &event) {
                return event.selection == selection && event.property == transfer;
            }).has_value();
        });
        const auto header = x.read(x.window, transfer, true);
        CHECK(header && header->type == incr && header->format == 32 && header->value_len == 1);
        std::string received;
        for (;;) {
            pump([&] {
                writePart();
                return x.event<xcb_property_notify_event_t>(XCB_PROPERTY_NOTIFY, [&](const auto &event) {
                    return event.atom == transfer && event.state == XCB_PROPERTY_NEW_VALUE;
                }).has_value();
            });
            const auto part = x.read(x.window, transfer, true);
            CHECK(part && part->type == plain && part->format == 8 && !part->bytes_after);
            if (!part->value_len) {
                break;
            }
            received.append(static_cast<const char *>(xcb_get_property_value(part.get())), part->value_len);
        }
        CHECK(received == payload);
        x.message(support, x.atom("XdndFinished"), {x.window, 1, copy, 0, 0});
        wayland.wait([&] { return data.finished == 1; });
        CHECK(data.performed == 1 && !data.cancelled);
        return;
    }

    world.aim(100, 30);
    mouse(true);
    pump([&] {
        return x.event<xcb_button_press_event_t>(XCB_BUTTON_PRESS, [&](const auto &event) { return event.event == x.window; }).has_value();
    });
    if (mode != "from-x-inline") {
        x.property(x.window, x.atom("XdndTypeList"), XCB_ATOM_ATOM, 32, 1, &plain);
    }
    x.property(x.window, x.atom("XdndActionList"), XCB_ATOM_ATOM, 32, 1, &copy);
    xcb_set_selection_owner(x.connection, x.window, selection, XCB_CURRENT_TIME);
    xcb_flush(x.connection);
    xcb_window_t proxy = XCB_WINDOW_NONE;
    pump([&] {
        world.aim(20 + (world.now / interval) % 2, 31);
        return (proxy = x.proxy()) != XCB_WINDOW_NONE;
    });
    x.message(proxy, x.atom("XdndEnter"), {x.window, 5u << 24, plain, 0, 0});
    wayland.wait([&] { return data.under == native.surface; });
    CHECK(data.offer && data.mime == textType);
    data.choose(1);
    wayland.wait([&] { return data.action == 1; });
    const auto status = x.atom("XdndStatus");
    x.message(proxy, x.atom("XdndPosition"), {x.window, 0, (20u << 16) | 31u, 0, copy});
    pump([&] {
        return x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
            return event.type == status && event.data.data32[0] == proxy && event.data.data32[1] & 1;
        }).has_value();
    });
    mouse(false);
    x.message(proxy, x.atom("XdndDrop"), {x.window, 0, XCB_CURRENT_TIME, 0, 0});
    wayland.wait([&] { return data.drops == 1; });
    Transfer pipe;
    wl_data_offer_receive(data.offer, textType, pipe.writeEnd.get());
    pipe.writeEnd = {};
    std::optional<xcb_selection_request_event_t> request;
    pump([&] {
        return (request = x.event<xcb_selection_request_event_t>(XCB_SELECTION_REQUEST, [&](const auto &event) {
            return event.selection == selection && event.target == plain;
        })).has_value();
    });
    const uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(x.connection, request->requestor, XCB_CW_EVENT_MASK, &mask);
    x.property(request->requestor, request->property, incr, 32, 1, &bytes);
    sendXdndSelection(x, *request);
    std::string received;
    bool eof = false;
    const auto readPart = [&] {
        std::array<char, 8192> buffer;
        const auto count = read(pipe.readEnd.get(), buffer.data(), buffer.size());
        CHECK(count >= 0 || errno == EAGAIN);
        if (count > 0) {
            received.append(buffer.data(), count);
        }
        eof = count == 0;
    };
    const auto waitForDelete = [&] {
        pump([&] {
            readPart();
            return x.event<xcb_property_notify_event_t>(XCB_PROPERTY_NOTIFY, [&](const auto &event) {
                return event.window == request->requestor && event.atom == request->property && event.state == XCB_PROPERTY_DELETE;
            }).has_value();
        });
    };
    waitForDelete();
    for (size_t offset = 0; offset < payload.size();) {
        const size_t count = std::min<size_t>(32768, payload.size() - offset);
        x.property(request->requestor, request->property, plain, 8, count, payload.data() + offset);
        waitForDelete();
        offset += count;
    }
    x.property(request->requestor, request->property, plain, 8, 0, nullptr);
    pump([&] {
        readPart();
        return eof;
    });
    CHECK(received == payload);
    wl_data_offer_finish(data.offer);
    const auto finished = x.atom("XdndFinished");
    pump([&] {
        return x.event<xcb_client_message_event_t>(XCB_CLIENT_MESSAGE, [&](const auto &event) {
            return event.type == finished && event.data.data32[0] == proxy && event.data.data32[1] == 1 && event.data.data32[2] == copy;
        }).has_value();
    });
}
