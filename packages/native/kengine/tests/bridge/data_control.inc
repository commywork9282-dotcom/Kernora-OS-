// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
template<class T>
T *global(Client &client, const wl_interface &interface, const std::function<void(T *)> &bound = {}, uint32_t newest = UINT32_MAX)
{
    struct Find {
        Client &client;
        const wl_interface &interface;
        const std::function<void(T *)> &bound;
        uint32_t newest;
        T *object = nullptr;
    } search{client, interface, bound, newest};
    auto *registryProxy = wl_display_get_registry(client.display);
    const wl_registry_listener listener{
        [](void *data, wl_registry *registry, uint32_t name, const char *type, uint32_t version) {
            auto &find = *static_cast<Find *>(data);
            const T *before = find.object;
            find.client.bind(registry, name, type, std::min(version, find.newest), find.interface, find.object);
            if (find.object != before && find.bound) {
                find.bound(find.object);
            }
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registryProxy, &listener, &search);
    client.sync();
    wl_registry_destroy(registryProxy);
    CHECK(search.object);
    return search.object;
}

void dataControl(World &world)
{
    Client manager(&world);
    const auto wlr = global<zwlr_data_control_manager_v1>(manager, zwlr_data_control_manager_v1_interface);
    auto *owner = manager.keep(zwlr_data_control_manager_v1_get_data_device(wlr, manager.seat));
    struct Owner {
        Client &client;
        unsigned initial = 0;
        unsigned offered = 0;
    } ownerState{manager};
    const zwlr_data_control_device_v1_listener ownerListener{
        [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *offer) { static_cast<Owner *>(data)->client.keep(offer); },
        [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *offer) {
            auto &events = *static_cast<Owner *>(data);
            ++(offer ? events.offered : events.initial);
        },
        [](void *, zwlr_data_control_device_v1 *) { CHECK(false); },
        [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *offer) {
            auto &events = *static_cast<Owner *>(data);
            ++(offer ? events.offered : events.initial);
        },
    };
    zwlr_data_control_device_v1_add_listener(owner, &ownerListener, &ownerState);
    manager.wait([&] { return ownerState.initial == 2; });

    unsigned cancellations = 0;
    const zwlr_data_control_source_v1_listener sourceListener{
        [](void *, zwlr_data_control_source_v1 *, const char *type, int fd) {
            CHECK(std::string_view(type) == textType);
            kdp::UniqueFd target(fd);
            writeText(target.get(), clipboardText);
        },
        [](void *data, zwlr_data_control_source_v1 *) { ++*static_cast<unsigned *>(data); },
    };
    for (bool primary : {false, true}) {
        auto *source = manager.keep(zwlr_data_control_manager_v1_create_data_source(wlr));
        zwlr_data_control_source_v1_add_listener(source, &sourceListener, &cancellations);
        zwlr_data_control_source_v1_offer(source, textType);
        if (primary) {
            zwlr_data_control_device_v1_set_primary_selection(owner, source);
        } else {
            zwlr_data_control_device_v1_set_selection(owner, source);
        }
    }
    manager.wait([&] { return ownerState.offered == 2; });
    CHECK(!world.engine.desktop().focused());

    Client observer(&world);
    const auto ext = global<ext_data_control_manager_v1>(observer, ext_data_control_manager_v1_interface);
    auto *device = observer.keep(ext_data_control_manager_v1_get_data_device(ext, observer.seat));
    struct State {
        Client &client;
        ext_data_control_offer_v1 *clipboard = nullptr;
        ext_data_control_offer_v1 *primary = nullptr;
        unsigned types = 0;
        bool cleared = false;
    } state{observer};
    const ext_data_control_device_v1_listener listener{
        [](void *data, ext_data_control_device_v1 *, ext_data_control_offer_v1 *offer) {
            static const ext_data_control_offer_v1_listener types{
                [](void *user, ext_data_control_offer_v1 *, const char *type) {
                    CHECK(std::string_view(type) == textType);
                    ++static_cast<State *>(user)->types;
                },
            };
            static_cast<State *>(data)->client.keep(offer);
            ext_data_control_offer_v1_add_listener(offer, &types, data);
        },
        [](void *data, ext_data_control_device_v1 *, ext_data_control_offer_v1 *offer) {
            auto &observed = *static_cast<State *>(data);
            observed.cleared |= observed.clipboard && !offer;
            observed.clipboard = offer;
        },
        [](void *, ext_data_control_device_v1 *) { CHECK(false); },
        [](void *data, ext_data_control_device_v1 *, ext_data_control_offer_v1 *offer) { static_cast<State *>(data)->primary = offer; },
    };
    ext_data_control_device_v1_add_listener(device, &listener, &state);
    observer.wait([&] { return state.clipboard && state.primary; });
    CHECK(state.types == 2 && cancellations == 0);
    for (auto *offer : {state.clipboard, state.primary}) {
        Transfer transfer;
        ext_data_control_offer_v1_receive(offer, textType, transfer.writeEnd.get());
        transfer.writeEnd = {};
        world.until([&] {
            CHECK(observer.dispatch() >= 0 && manager.dispatch() >= 0);
            return transfer.done(clipboardText);
        });
    }
    CHECK(cancellations == 0);
    ext_data_control_device_v1_set_selection(device, nullptr);
    observer.wait([&] { return state.cleared; });
    manager.wait([&] { return cancellations == 1; });
    CHECK(state.primary);
}
