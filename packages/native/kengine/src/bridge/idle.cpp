// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "idle.h"

#include "ext-idle-notify-v1-server.h"
#include "idle-server.h"
#include "idle-inhibit-unstable-v1-server.h"
#include "surface.h"

namespace bridge
{
namespace
{
struct Voice {
    void (*idled)(wl_resource *) = nullptr;
    void (*resumed)(wl_resource *) = nullptr;
};
constexpr Voice notifier{ext_idle_notification_v1_send_idled, ext_idle_notification_v1_send_resumed};
constexpr Voice oldTimeout{org_kde_kwin_idle_timeout_send_idle, org_kde_kwin_idle_timeout_send_resumed};

class IdleObject final : private kdp::IdleEvents
{
public:
    IdleObject(wl_resource *resource, Client &client, const Voice &voice, uint32_t timeout, bool inputOnly)
        : IdleObject(resource, client)
    {
        m_voice = voice;
        kdp::idle::watch(client.channel(), m_id, timeout, inputOnly);
        client.flush();
    }

    IdleObject(wl_resource *resource, Surface &surface)
        : IdleObject(resource, surface.client())
    {
        kdp::idle::inhibit(m_client.channel(), m_id, surface.node());
        m_client.flush();
    }

    ~IdleObject() override
    {
        m_client.display().destroy(m_id);
        m_client.flush();
    }

    void poke()
    {
        kdp::idle::poke(m_client.channel(), m_id);
        m_client.flush();
    }

private:
    IdleObject(wl_resource *resource, Client &client)
        : m_resource(resource)
        , m_client(client)
        , m_id(client.display().allocate_id(kdp::ObjectType::idle))
    {
        client.display().listen(m_id, static_cast<kdp::IdleEvents *>(this));
        kdp::connection::get_idle(client.channel(), Client::home, m_id);
    }

    void idled() override { m_voice.idled(m_resource); }
    void resumed() override { m_voice.resumed(m_resource); }

    wl_resource *m_resource;
    Client &m_client;
    uint32_t m_id;
    Voice m_voice;
};

template<bool inputOnly>
void getNotification(wl_client *client, wl_resource *manager, uint32_t id, uint32_t timeout, wl_resource *)
{
    static const struct ext_idle_notification_v1_interface calls{letGo};
    make<IdleObject>(client, ext_idle_notification_v1_interface, &calls, wl_resource_get_version(manager),
                     id, Client::of(client), notifier, timeout, inputOnly);
}
}

void announceIdle(wl_display *display)
{
    static const struct ext_idle_notifier_v1_interface notifierCalls{
        letGo, getNotification<false>, getNotification<true>,
    };
    wl_global_create(display, &ext_idle_notifier_v1_interface, 2, nullptr,
                     [](wl_client *client, void *, uint32_t version, uint32_t id) {
                         makePlain(client, ext_idle_notifier_v1_interface, &notifierCalls, version, id);
                     });
    static const struct org_kde_kwin_idle_interface oldCalls{
        [](wl_client *client, wl_resource *, uint32_t id, wl_resource *, uint32_t timeout) {
            static const struct org_kde_kwin_idle_timeout_interface calls{letGo, on<&IdleObject::poke>};
            make<IdleObject>(client, org_kde_kwin_idle_timeout_interface, &calls, 1, id, Client::of(client), oldTimeout, timeout, false);
        },
    };
    wl_global_create(display, &org_kde_kwin_idle_interface, 1, nullptr, [](wl_client *client, void *, uint32_t, uint32_t id) {
        makePlain(client, org_kde_kwin_idle_interface, &oldCalls, 1, id);
    });
    static const struct zwp_idle_inhibit_manager_v1_interface managerCalls{
        letGo,
        [](wl_client *client, wl_resource *, uint32_t id, wl_resource *surface) {
            static const struct zwp_idle_inhibitor_v1_interface calls{letGo};
            make<IdleObject>(client, zwp_idle_inhibitor_v1_interface, &calls, 1, id, *from<Surface>(surface));
        },
    };
    wl_global_create(display, &zwp_idle_inhibit_manager_v1_interface, 1, nullptr,
                     [](wl_client *client, void *, uint32_t, uint32_t id) {
                         makePlain(client, zwp_idle_inhibit_manager_v1_interface, &managerCalls, 1, id);
                     });
}
}
