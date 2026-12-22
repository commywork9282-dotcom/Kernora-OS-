// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
constexpr char textType[] = "text/plain";
constexpr std::string_view clipboardText = "copied from Wayland";
constexpr std::string_view primaryText = "selected in Wayland";
constexpr std::string_view nativeText = "copied from KDP";

void writeText(int fd, std::string_view text)
{
    CHECK(write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size()));
}

struct Transfer {
    Transfer()
    {
        int pair[2];
        CHECK(pipe2(pair, O_CLOEXEC | O_NONBLOCK) == 0);
        readEnd = kdp::UniqueFd(pair[0]);
        writeEnd = kdp::UniqueFd(pair[1]);
    }
    bool done(std::string_view expected, const std::source_location &location = std::source_location::current())
    {
        char bytes[128];
        const auto size = read(readEnd.get(), bytes, sizeof(bytes));
        if (size < 0) {
            CHECK(errno == EAGAIN);
            return false;
        }
        if (std::string_view(bytes, size) != expected) {
            std::fprintf(stderr, "selection expected '%.*s', got '%.*s' (%zd bytes)\n",
                         static_cast<int>(expected.size()), expected.data(), static_cast<int>(size), bytes, size);
            check(false, "selection content", location);
        }
        return true;
    }

    kdp::UniqueFd readEnd;
    kdp::UniqueFd writeEnd;
};

struct Selections {
    explicit Selections(Client &owner)
        : client(&owner)
        , clipboard(owner.keep(wl_data_device_manager_get_data_device(owner.dataManager, owner.seat)))
        , primary(owner.keep(zwp_primary_selection_device_manager_v1_get_device(owner.primary, owner.seat)))
    {
        static const wl_data_device_listener clipboardListener{
            .data_offer = [](void *user, wl_data_device *, wl_data_offer *offered) {
                auto &self = *static_cast<Selections *>(user);
                self.client->keep(offered);
                static const wl_data_offer_listener offerListener{
                    .offer = [](void *data, wl_data_offer *, const char *type) {
                        CHECK(std::string_view(type) == textType);
                        ++static_cast<Selections *>(data)->clipboardTypes;
                    },
                    .source_actions = [](void *, wl_data_offer *, uint32_t) {},
                    .action = [](void *, wl_data_offer *, uint32_t) {},
                };
                wl_data_offer_add_listener(offered, &offerListener, user);
            },
            .enter = [](void *, wl_data_device *, uint32_t, wl_surface *, wl_fixed_t, wl_fixed_t, wl_data_offer *) {},
            .leave = [](void *, wl_data_device *) {},
            .motion = [](void *, wl_data_device *, uint32_t, wl_fixed_t, wl_fixed_t) {},
            .drop = [](void *, wl_data_device *) {},
            .selection = [](void *user, wl_data_device *, wl_data_offer *offer) {
                static_cast<Selections *>(user)->clipboardOffer = offer;
            },
        };
        static const zwp_primary_selection_device_v1_listener primaryListener{
            .data_offer = [](void *user, zwp_primary_selection_device_v1 *, zwp_primary_selection_offer_v1 *offered) {
                auto &self = *static_cast<Selections *>(user);
                self.client->keep(offered);
                static const zwp_primary_selection_offer_v1_listener offerListener{
                    [](void *data, zwp_primary_selection_offer_v1 *, const char *type) {
                        CHECK(std::string_view(type) == textType);
                        ++static_cast<Selections *>(data)->primaryTypes;
                    },
                };
                zwp_primary_selection_offer_v1_add_listener(offered, &offerListener, user);
            },
            .selection = [](void *user, zwp_primary_selection_device_v1 *, zwp_primary_selection_offer_v1 *offer) {
                static_cast<Selections *>(user)->primaryOffer = offer;
            },
        };
        wl_data_device_add_listener(clipboard, &clipboardListener, this);
        zwp_primary_selection_device_v1_add_listener(primary, &primaryListener, this);
    }
    void offer(uint32_t serial)
    {
        auto *clipboardSource = client->keep(wl_data_device_manager_create_data_source(client->dataManager));
        static const wl_data_source_listener clipboardListener{
            .target = [](void *, wl_data_source *, const char *) {},
            .send = [](void *, wl_data_source *, const char *type, int fd) {
                CHECK(std::string_view(type) == textType);
                kdp::UniqueFd target(fd);
                writeText(target.get(), clipboardText);
            },
            .cancelled = [](void *user, wl_data_source *) { ++static_cast<Selections *>(user)->cancelled; },
            .dnd_drop_performed = [](void *, wl_data_source *) {},
            .dnd_finished = [](void *, wl_data_source *) {},
            .action = [](void *, wl_data_source *, uint32_t) {},
        };
        wl_data_source_add_listener(clipboardSource, &clipboardListener, this);
        wl_data_source_offer(clipboardSource, textType);
        wl_data_device_set_selection(clipboard, clipboardSource, serial);

        auto *primarySource = client->keep(zwp_primary_selection_device_manager_v1_create_source(client->primary));
        static const zwp_primary_selection_source_v1_listener primaryListener{
            .send = [](void *, zwp_primary_selection_source_v1 *, const char *type, int fd) {
                CHECK(std::string_view(type) == textType);
                kdp::UniqueFd target(fd);
                writeText(target.get(), primaryText);
            },
            .cancelled = [](void *user, zwp_primary_selection_source_v1 *) { ++static_cast<Selections *>(user)->cancelled; },
        };
        zwp_primary_selection_source_v1_add_listener(primarySource, &primaryListener, this);
        zwp_primary_selection_source_v1_offer(primarySource, textType);
        zwp_primary_selection_device_v1_set_selection(primary, primarySource, serial);
    }
    void receive(int kind, Transfer &transfer)
    {
        if (kind == 1) {
            CHECK(clipboardOffer);
            wl_data_offer_receive(clipboardOffer, textType, transfer.writeEnd.get());
        } else {
            CHECK(primaryOffer);
            zwp_primary_selection_offer_v1_receive(primaryOffer, textType, transfer.writeEnd.get());
        }
        transfer.writeEnd = {};
    }

    Client *client;
    wl_data_device *clipboard;
    zwp_primary_selection_device_v1 *primary;
    wl_data_offer *clipboardOffer = nullptr;
    zwp_primary_selection_offer_v1 *primaryOffer = nullptr;
    int clipboardTypes = 0;
    int primaryTypes = 0;
    int cancelled = 0;
};

kdp::UniqueFd nativeSocket(World &world)
{
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) == 0);
    CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), 0));
    ++world.connections;
    return kdp::UniqueFd(pair[1]);
}

struct Native {
    explicit Native(World &world)
        : channel(nativeSocket(world))
    {
        kdp::connection::hello(channel, 1, kdp::kdp_version, "selection test");
        kdp::connection::get_seat(channel, 1, seat);
        kdp::connection::create_layer(channel, 1, root);
        kdp::connection::create_window(channel, 1, window, root, 1);
        kdp::connection::create_transaction(channel, 1, transaction);
        world.until([&] { dispatch(); return configure != 0; });
        kdp::window::ack_configure(channel, window, configure);
        kdp::transaction::set_size(channel, transaction, root, 18, 18);
        kdp::transaction::set_color(channel, transaction, root, 0, 0, 1, 1);
        kdp::transaction::commit(channel, transaction, 0);
        world.until([&] { dispatch(); return serial != 0; });
    }
    void dispatch()
    {
        CHECK(channel.flush());
        CHECK(channel.receive());
        while (auto event = channel.next()) {
            CHECK(event->object() != 1 || event->opcode() != kdp::ConnectionEvent::error);
            if (event->object() == window && event->opcode() == kdp::WindowEvent::configure) {
                CHECK(event->read(configure));
            } else if (event->object() == seat && event->opcode() == kdp::SeatEvent::keyboard_enter) {
                CHECK(event->read(serial));
            } else if (event->object() == seat && event->opcode() == kdp::SeatEvent::selection) {
                uint32_t kind = 0;
                uint32_t number = 0;
                std::string_view types;
                CHECK(event->read(kind) && event->read(number) && event->read(types) && event->done());
                CHECK(kind == 1 || kind == 2);
                CHECK(number == 0 || types == textType);
                selection[kind] = number;
            } else if ((event->object() == 6 || event->object() == 7) && event->opcode() == kdp::SourceEvent::send) {
                std::string_view type;
                kdp::UniqueFd target;
                CHECK(event->read(type) && event->read(target) && event->done() && type == textType);
                writeText(target.get(), nativeText);
            }
        }
    }
    void offer(uint32_t kind)
    {
        const uint32_t source = 5 + kind;
        kdp::connection::create_source(channel, 1, source);
        kdp::source::add_type(channel, source, textType);
        kdp::seat::set_selection(channel, seat, kind, serial, source);
    }

    static constexpr uint32_t seat = 2;
    static constexpr uint32_t root = 3;
    static constexpr uint32_t window = 4;
    static constexpr uint32_t transaction = 5;
    kdp::Channel channel;
    uint32_t serial = 0;
    uint32_t configure = 0;
    std::array<uint32_t, 3> selection{};
};

void clipboard(World &world)
{
    Client sender(&world);
    Window from(sender);
    Input senderInput(sender);
    Selections offers(sender);
    from.configure(sender);
    Buffer senderImage(sender, 60, 56, redWord);
    painted(sender, from.surface, senderImage);
    sender.wait([&] { return senderInput.focus == from.surface; });
    offers.offer(senderInput.keySerial);
    sender.wait([&] { return offers.clipboardOffer && offers.primaryOffer; });

    Client receiver(&world);
    Window to(receiver);
    Input receiverInput(receiver);
    Selections received(receiver);
    to.configure(receiver);
    Buffer receiverImage(receiver, 46, 40, greenWord);
    painted(receiver, to.surface, receiverImage);
    receiver.wait([&] { return receiverInput.focus == to.surface && received.clipboardOffer && received.primaryOffer; });
    CHECK(received.clipboardTypes == 1 && received.primaryTypes == 1);
    const auto receiverArea = world.focused();
    for (int kind : {1, 2}) {
        Transfer transfer;
        received.receive(kind, transfer);
        world.until([&] {
            CHECK(sender.dispatch() >= 0 && receiver.dispatch() >= 0);
            return transfer.done(kind == 1 ? clipboardText : primaryText);
        });
    }

    {
        Native native(world);
        for (uint32_t kind : {1, 2}) {
            CHECK(native.selection[kind] != 0);
            Transfer transfer;
            kdp::seat::receive(native.channel, Native::seat, kind, native.selection[kind], textType, std::move(transfer.writeEnd));
            world.until([&] {
                CHECK(sender.dispatch() >= 0);
                native.dispatch();
                return transfer.done(kind == 1 ? clipboardText : primaryText);
            });
        }
        for (uint32_t kind : {1, 2}) {
            native.offer(kind);
            native.dispatch();
        }
        sender.wait([&] { return offers.cancelled == 2; });
        world.click(receiverArea.x + 2, receiverArea.y + 2);
        receiver.wait([&] { return receiverInput.focus == to.surface && received.clipboardTypes >= 2 && received.primaryTypes >= 2; });
        for (int kind : {1, 2}) {
            Transfer transfer;
            received.receive(kind, transfer);
            world.until([&] {
                CHECK(receiver.dispatch() >= 0);
                native.dispatch();
                return transfer.done(nativeText);
            });
        }
    }
    receiver.wait([&] { return !received.clipboardOffer && !received.primaryOffer; });
}
