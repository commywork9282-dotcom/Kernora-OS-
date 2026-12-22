// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "data_control.h"

#include "seat.h"

#include <ext-data-control-v1-server.h>
#include <wlr-data-control-unstable-v1-server.h>

namespace bridge
{
namespace
{
struct Offer {
    Offer(Selection &from, uint32_t serial)
        : selection(from)
        , number(serial)
    {
    }
    void receive(const char *type, int32_t fd)
    {
        selection.receive(number, type, kdp::UniqueFd(fd));
    }

    Selection &selection;
    uint32_t number;
};

template<bool Ext>
struct Control {
    static constexpr int version = Ext ? 1 : 2;
    static constexpr auto &manager = Ext ? ext_data_control_manager_v1_interface : zwlr_data_control_manager_v1_interface;
    static constexpr auto &device = Ext ? ext_data_control_device_v1_interface : zwlr_data_control_device_v1_interface;
    static constexpr auto &source = Ext ? ext_data_control_source_v1_interface : zwlr_data_control_source_v1_interface;
    static constexpr auto &offer = Ext ? ext_data_control_offer_v1_interface : zwlr_data_control_offer_v1_interface;

    static void createSource(wl_client *client, wl_resource *, uint32_t id)
    {
        Selection::makeSource(client, source, id, Ext ? ext_data_control_source_v1_send_send : zwlr_data_control_source_v1_send_send,
                              Ext ? ext_data_control_source_v1_send_cancelled : zwlr_data_control_source_v1_send_cancelled);
    }

    static void changed(wl_resource *resource, Selection &selection, uint32_t number, const std::vector<std::string> &types)
    {
        const bool primary = selection.kind() == Selection::Kind::Primary;
        wl_resource *offered = nullptr;
        if (number) {
            wl_client *client = wl_resource_get_client(resource);
            offered = wl_resource_create(client, &offer, 1, 0);
            if (!offered) {
                wl_client_post_no_memory(client);
                return;
            }
            using Calls = std::conditional_t<Ext, struct ext_data_control_offer_v1_interface, struct zwlr_data_control_offer_v1_interface>;
            static const Calls calls{on<&Offer::receive>, letGo};
            wl_resource_set_implementation(offered, &calls, new Offer(selection, number), discard<Offer>);
            (Ext ? ext_data_control_device_v1_send_data_offer : zwlr_data_control_device_v1_send_data_offer)(resource, offered);
            for (const auto &type : types) {
                (Ext ? ext_data_control_offer_v1_send_offer : zwlr_data_control_offer_v1_send_offer)(offered, type.c_str());
            }
        }
        if (primary) {
            (Ext ? ext_data_control_device_v1_send_primary_selection : zwlr_data_control_device_v1_send_primary_selection)(resource, offered);
        } else {
            (Ext ? ext_data_control_device_v1_send_selection : zwlr_data_control_device_v1_send_selection)(resource, offered);
        }
    }

    template<Selection::Kind Kind>
    static void set(wl_client *, wl_resource *resource, wl_resource *source)
    {
        if (!from<Seat>(resource)->selection(Kind).offer(source, 0)) {
            wl_resource_post_error(resource, Ext ? static_cast<uint32_t>(EXT_DATA_CONTROL_DEVICE_V1_ERROR_USED_SOURCE)
                                                  : static_cast<uint32_t>(ZWLR_DATA_CONTROL_DEVICE_V1_ERROR_USED_SOURCE),
                                   "the source was used already");
        }
    }

    static void createDevice(wl_client *client, wl_resource *parent, uint32_t id, wl_resource *seatResource)
    {
        Seat *seat = from<Seat>(seatResource);
        using Calls = std::conditional_t<Ext, struct ext_data_control_device_v1_interface, struct zwlr_data_control_device_v1_interface>;
        static const Calls calls{set<Selection::Kind::Clipboard>, letGo, set<Selection::Kind::Primary>};
        const int bound = wl_resource_get_version(parent);
        if (auto *resource = makePlain(client, device, &calls, bound, id, seat, [](wl_resource *gone) {
                Seat &owner = *from<Seat>(gone);
                owner.selection(Selection::Kind::Clipboard).unwatch(gone);
                owner.selection(Selection::Kind::Primary).unwatch(gone);
            })) {
            seat->selection(Selection::Kind::Clipboard).watch(resource, changed);
            if (Ext || bound >= ZWLR_DATA_CONTROL_DEVICE_V1_PRIMARY_SELECTION_SINCE_VERSION) {
                seat->selection(Selection::Kind::Primary).watch(resource, changed);
            }
        }
    }

    static void bind(wl_client *client, void *, uint32_t version, uint32_t id)
    {
        using Calls = std::conditional_t<Ext, struct ext_data_control_manager_v1_interface, struct zwlr_data_control_manager_v1_interface>;
        static const Calls calls{createSource, createDevice, letGo};
        if (makePlain(client, manager, &calls, static_cast<int>(version), id)) {
            Client::of(client).seat().watchSelection();
        }
    }
};
}

void announceDataControl(wl_display *display)
{
    wl_global_create(display, &Control<false>::manager, Control<false>::version, nullptr, Control<false>::bind);
    wl_global_create(display, &Control<true>::manager, Control<true>::version, nullptr, Control<true>::bind);
}
}
