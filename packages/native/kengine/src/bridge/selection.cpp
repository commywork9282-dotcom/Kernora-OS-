// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "selection.h"

#include "seat.h"
#include "surface.h"
#include "text.h"
#include "toplevel_drag.h"

#include <algorithm>
#include <primary-selection-unstable-v1-server.h>

namespace bridge
{
namespace
{
constexpr size_t mostTypes = 256;
constexpr size_t longestType = 255;
constexpr size_t mostBytes = 32768;
}

class Source final : public Linked<Source>, private kdp::SourceEvents, public DragSource
{
public:
    Source(wl_resource *resource, Selection::Send deliver, Selection::Cancel cancel, bool managed = false)
        : Linked(this)
        , m_resource(resource)
        , m_client(Client::of(resource))
        , m_send(deliver)
        , m_cancel(cancel)
        , m_managed(managed)
    {
    }
    ~Source() override
    {
        if (m_toplevelDrag) {
            m_toplevelDrag->sourceGone();
        }
        if (m_dragged) {
            m_client.seat().drag().forget(*this);
        }
        if (m_id) {
            m_client.display().destroy(m_id);
        }
    }
    void offer(const char *type)
    {
        if ((m_managed || m_dragged) && m_used) {
            wl_resource_post_error(m_resource, 1, "the source was used already");
            return;
        }
        const std::string_view name = type;
        const bool good = !name.empty() && name.size() <= longestType && name.find('\n') == std::string_view::npos && readable(name);
        if (good && m_types.size() < mostTypes && m_bytes + name.size() + 1 <= mostBytes && std::ranges::find(m_types, name) == m_types.end()) {
            m_bytes += name.size() + 1;
            m_types.emplace_back(name);
        }
    }
    void set_actions(uint32_t actions)
    {
        if (actions & ~7u) {
            wl_resource_post_error(m_resource, WL_DATA_SOURCE_ERROR_INVALID_ACTION_MASK, "invalid drag action mask");
        } else if (m_used || m_forDrag) {
            wl_resource_post_error(m_resource, WL_DATA_SOURCE_ERROR_INVALID_SOURCE, "drag actions already fixed");
        } else {
            m_forDrag = true;
            m_actions = actions;
        }
    }
    bool dragOnly() const
    {
        return m_forDrag || m_toplevelDrag;
    }
    bool used() const
    {
        return m_used;
    }
    void drag(Surface &origin, Surface *icon, uint32_t serial)
    {
        m_used = m_dragged = true;
        const uint32_t actions = wl_resource_get_version(m_resource) < WL_DATA_SOURCE_ACTION_SINCE_VERSION ? 1 : m_actions;
        if (!m_client.seat().drag().start(this, serial, origin, icon, actions, m_types)) {
            ended(false);
        } else if (m_toplevelDrag) {
            m_toplevelDrag->started();
        }
    }
    DragSource *forToplevel()
    {
        return !m_used && !m_toplevelDrag ? this : nullptr;
    }
    void setToplevelDrag(ToplevelDrag &drag)
    {
        m_toplevelDrag = drag.link();
    }
    void target(std::string_view type) override
    {
        const std::string name(type);
        wl_data_source_send_target(m_resource, name.empty() ? nullptr : name.c_str());
    }
    void action(uint32_t action) override
    {
        if (wl_resource_get_version(m_resource) >= WL_DATA_SOURCE_ACTION_SINCE_VERSION) {
            wl_data_source_send_action(m_resource, action);
        }
    }
    void transfer(std::string_view type, kdp::UniqueFd to) override
    {
        send(type, std::move(to));
    }
    void performed() override
    {
        if (m_toplevelDrag) {
            m_toplevelDrag->ended();
        }
        if (wl_resource_get_version(m_resource) >= WL_DATA_SOURCE_DND_DROP_PERFORMED_SINCE_VERSION) {
            wl_data_source_send_dnd_drop_performed(m_resource);
        }
    }
    void ended(bool success) override
    {
        if (m_toplevelDrag) {
            m_toplevelDrag->ended();
        }
        if (!success) {
            refuse();
        } else if (wl_resource_get_version(m_resource) >= WL_DATA_SOURCE_DND_FINISHED_SINCE_VERSION) {
            wl_data_source_send_dnd_finished(m_resource);
        }
    }
    uint32_t start()
    {
        if (m_used || m_forDrag || m_toplevelDrag) {
            return 0;
        }
        m_used = true;
        m_id = m_client.display().allocate_id(kdp::ObjectType::source);
        kdp::connection::create_source(m_client.channel(), Client::home, m_id);
        m_client.display().listen(m_id, static_cast<kdp::SourceEvents *>(this));
        for (const std::string &type : m_types) {
            kdp::source::add_type(m_client.channel(), m_id, type);
        }
        return m_id;
    }
    void refuse()
    {
        m_cancel(m_resource);
    }

private:
    void send(std::string_view type, kdp::UniqueFd to) override
    {
        const std::string name(type);
        m_send(m_resource, name.c_str(), to.get());
    }
    void cancelled() override
    {
        m_client.display().destroy(std::exchange(m_id, 0));
        refuse();
    }

    wl_resource *m_resource;
    Client &m_client;
    Selection::Send m_send;
    Selection::Cancel m_cancel;
    bool m_managed;
    std::vector<std::string> m_types;
    size_t m_bytes = 0;
    uint32_t m_id = 0;
    bool m_used = false;
    bool m_forDrag = false;
    bool m_dragged = false;
    Link<ToplevelDrag> m_toplevelDrag;
    uint32_t m_actions = 0;
};

namespace
{
struct Offer {
    Offer(wl_resource *, Selection &from, uint32_t which)
        : selection(from)
        , number(which)
    {
    }
    void receive(const char *type, int32_t fd)
    {
        selection.receive(number, type, kdp::UniqueFd(fd));
    }

    Selection &selection;
    uint32_t number;
};

const struct wl_data_offer_interface offerCalls = {
    .accept = ignore<uint32_t, const char *>,
    .receive = on<&Offer::receive>,
    .destroy = letGo,
    .finish = [](wl_client *, wl_resource *offer) {
        wl_resource_post_error(offer, WL_DATA_OFFER_ERROR_INVALID_FINISH, "a clipboard offer cannot be finished");
    },
    .set_actions = [](wl_client *, wl_resource *offer, uint32_t, uint32_t) {
        wl_resource_post_error(offer, WL_DATA_OFFER_ERROR_INVALID_OFFER, "a clipboard offer has no drag actions");
    },
};
const struct zwp_primary_selection_offer_v1_interface primaryOfferCalls = {
    .receive = on<&Offer::receive>,
    .destroy = letGo,
};

const struct wl_data_source_interface sourceCalls = {
    .offer = on<&Source::offer>,
    .destroy = letGo,
    .set_actions = on<&Source::set_actions>,
};
const struct zwp_primary_selection_source_v1_interface primarySourceCalls = {
    .offer = on<&Source::offer>,
    .destroy = letGo,
};

void setSelection(wl_client *, wl_resource *device, wl_resource *source, uint32_t serial)
{
    if (Selection *selection = from<Selection>(device)) {
        Source *data = from<Source>(source);
        if (selection->kind() == Selection::Kind::Clipboard && data && !data->used() && data->dragOnly()) {
            wl_resource_post_error(source, WL_DATA_SOURCE_ERROR_INVALID_SOURCE, "a drag source is not a clipboard source");
            return;
        }
        if (!selection->offer(source, serial) && selection->kind() == Selection::Kind::Clipboard) {
            wl_resource_post_error(device, WL_DATA_DEVICE_ERROR_USED_SOURCE, "the source was used already");
        }
    }
}

const struct wl_data_device_interface deviceCalls = {
    .start_drag =
        [](wl_client *, wl_resource *device, wl_resource *source, wl_resource *origin, wl_resource *icon, uint32_t serial) {
            auto *data = from<Source>(source);
            auto *picture = from<Surface>(icon);
            auto &surface = *from<Surface>(origin);
            if (picture) {
                picture->followPointer();
            }
            if (data && data->used()) {
                wl_resource_post_error(device, WL_DATA_DEVICE_ERROR_USED_SOURCE, "the source was used already");
            } else if (picture && (picture->role() || !picture->take(RoleKind::DragIcon))) {
                wl_resource_post_error(device, WL_DATA_DEVICE_ERROR_ROLE, "the surface has another role");
            } else if (data) {
                data->drag(surface, picture, serial);
            } else {
                surface.client().seat().drag().start(nullptr, serial, surface, picture, 0, {});
            }
        },
    .set_selection = setSelection,
    .release = letGo,
};
const struct zwp_primary_selection_device_v1_interface primaryDeviceCalls = {
    .set_selection = setSelection,
    .destroy = letGo,
};

template<Selection::Kind Which>
void createSource(wl_client *client, wl_resource *manager, uint32_t id)
{
    const int version = wl_resource_get_version(manager);
    if constexpr (Which == Selection::Kind::Clipboard) {
        make<Source>(client, wl_data_source_interface, &sourceCalls, version, id, wl_data_source_send_send, wl_data_source_send_cancelled);
    } else {
        make<Source>(client, zwp_primary_selection_source_v1_interface, &primarySourceCalls, version, id, zwp_primary_selection_source_v1_send_send,
                     zwp_primary_selection_source_v1_send_cancelled);
    }
}

template<Selection::Kind Which>
void createDevice(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *)
{
    constexpr bool clipboard = Which == Selection::Kind::Clipboard;
    const wl_interface &interface = clipboard ? wl_data_device_interface : zwp_primary_selection_device_v1_interface;
    const void *calls = clipboard ? static_cast<const void *>(&deviceCalls) : static_cast<const void *>(&primaryDeviceCalls);
    Selection &selection = Client::of(client).seat().selection(Which);
    wl_resource *device = makePlain(client, interface, calls, wl_resource_get_version(manager), id, &selection, [](wl_resource *gone) {
        if (Selection *from_ = from<Selection>(gone)) {
            from_->forgetDevice(gone);
        }
    });
    if (device) {
        selection.addDevice(device);
    }
}

const struct wl_data_device_manager_interface managerCalls = {
    .create_data_source = createSource<Selection::Kind::Clipboard>,
    .get_data_device = createDevice<Selection::Kind::Clipboard>,
};
const struct zwp_primary_selection_device_manager_v1_interface primaryManagerCalls = {
    .create_source = createSource<Selection::Kind::Primary>,
    .get_device = createDevice<Selection::Kind::Primary>,
    .destroy = letGo,
};
}

DragSource *dragSourceForToplevel(wl_resource *source)
{
    return from<Source>(source)->forToplevel();
}

void assignToplevelDrag(wl_resource *source, ToplevelDrag &drag)
{
    from<Source>(source)->setToplevelDrag(drag);
}

void Selection::makeSource(wl_client *client, const wl_interface &interface, uint32_t id, Send send, Cancel cancel)
{
    static const struct {
        void (*offer)(wl_client *, wl_resource *, const char *);
        void (*destroy)(wl_client *, wl_resource *);
    } calls{on<&Source::offer>, letGo};
    make<Source>(client, interface, &calls, 1, id, send, cancel, true);
}

void Selection::announce(wl_display *display)
{
    wl_global_create(display, &wl_data_device_manager_interface, 3, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, wl_data_device_manager_interface, &managerCalls, static_cast<int>(version), id);
    });
    wl_global_create(display, &zwp_primary_selection_device_manager_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zwp_primary_selection_device_manager_v1_interface, &primaryManagerCalls, static_cast<int>(version), id);
    });
}

Selection::Selection(Client &client, Seat &seat, Kind kind)
    : m_client(client)
    , m_seat(seat)
    , m_kind(kind)
{
}

Selection::~Selection() = default;

void Selection::addDevice(wl_resource *device)
{
    m_devices.push_back(device);
    if (m_kind == Kind::Clipboard) {
        m_seat.drag().addDevice(device);
    }
    if (m_seat.focused()) {
        showTo(device);
    }
}

void Selection::forgetDevice(wl_resource *device)
{
    std::erase(m_devices, device);
    if (m_kind == Kind::Clipboard) {
        m_seat.drag().removeDevice(device);
    }
}

void Selection::awaitSnapshot()
{
    m_known = false;
}

void Selection::watch(wl_resource *device, Changed changed)
{
    m_watchers.push_back({device, changed});
    if (m_known) {
        changed(device, *this, m_number, m_types);
    }
}

void Selection::unwatch(wl_resource *device)
{
    std::erase_if(m_watchers, [device](const Watch &watch) { return watch.device == device; });
}

bool Selection::offer(wl_resource *resource, uint32_t serial)
{
    Source *source = from<Source>(resource);
    uint32_t id = 0;
    if (source) {
        id = source->start();
        if (!id) {
            return false;
        }
    }
    kdp::seat::set_selection(m_client.channel(), m_seat.id(), static_cast<uint32_t>(m_kind), serial, id);
    return true;
}

void Selection::receive(uint32_t number, const char *type, kdp::UniqueFd to)
{
    if (number == m_number && std::ranges::find(m_types, type) != m_types.end()) {
        kdp::seat::receive(m_client.channel(), m_seat.id(), static_cast<uint32_t>(m_kind), number, type, std::move(to));
    }
}

void Selection::set(uint32_t number, std::string_view types)
{
    const bool changed = !m_known || m_number != number;
    m_known = true;
    m_number = number;
    m_types.clear();
    while (!types.empty()) {
        const size_t end = std::min(types.find('\n'), types.size());
        if (end > 0) {
            m_types.emplace_back(types.substr(0, end));
        }
        types.remove_prefix(std::min(end + 1, types.size()));
    }
    if (m_seat.focused()) {
        show();
    }
    if (changed) {
        for (const Watch &watch : m_watchers) {
            watch.changed(watch.device, *this, m_number, m_types);
        }
    }
}

void Selection::show()
{
    for (wl_resource *device : m_devices) {
        showTo(device);
    }
}

void Selection::showTo(wl_resource *device)
{
    const bool clipboard = m_kind == Kind::Clipboard;
    wl_resource *offer = nullptr;
    if (m_number) {
        const wl_interface &interface = clipboard ? wl_data_offer_interface : zwp_primary_selection_offer_v1_interface;
        const void *calls = clipboard ? static_cast<const void *>(&offerCalls) : static_cast<const void *>(&primaryOfferCalls);
        offer = wl_resource_create(m_client.wayland(), &interface, wl_resource_get_version(device), 0);
        if (!offer) {
            wl_client_post_no_memory(m_client.wayland());
            return;
        }
        wl_resource_set_implementation(offer, calls, new Offer(offer, *this, m_number), discard<Offer>);
        if (clipboard) {
            wl_data_device_send_data_offer(device, offer);
        } else {
            zwp_primary_selection_device_v1_send_data_offer(device, offer);
        }
        for (const std::string &type : m_types) {
            if (clipboard) {
                wl_data_offer_send_offer(offer, type.c_str());
            } else {
                zwp_primary_selection_offer_v1_send_offer(offer, type.c_str());
            }
        }
    }
    if (clipboard) {
        wl_data_device_send_selection(device, offer);
    } else {
        zwp_primary_selection_device_v1_send_selection(device, offer);
    }
}

Selection::Kind Selection::kind() const
{
    return m_kind;
}
}
