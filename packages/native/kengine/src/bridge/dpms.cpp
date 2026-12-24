// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dpms.h"

#include "dpms-server.h"
#include "connection.h"
#include "screens.h"

#include <algorithm>
#include <map>

namespace bridge
{
namespace
{
class Power final : private kdp::ScreensEvents
{
public:
    Power(wl_display *display, kdp::Display &engine)
        : m_engine(engine)
        , m_id(engine.allocate_id(kdp::ObjectType::screens))
    {
        wl_display_add_destroy_listener(display, &m_gone.listener);
        engine.listen(m_id, static_cast<kdp::ScreensEvents *>(this));
        kdp::connection::get_screens(engine.channel(), Client::home, m_id);
        engine.flush();
        static const struct org_kde_kwin_dpms_manager_interface calls{get};
        wl_global_create(display, &org_kde_kwin_dpms_manager_interface, 1, this,
                         [](wl_client *client, void *data, uint32_t, uint32_t id) {
                             makePlain(client, org_kde_kwin_dpms_manager_interface, &calls, 1, id, data);
                         });
    }

private:
    struct Panel {
        std::string connector;
        uint32_t mode = 0;
        bool supported = false;
    };
    struct Binding {
        Binding(wl_resource *made, Power &parent, std::string name)
            : resource(made), owner(parent), connector(std::move(name))
        {
            owner.m_bindings.push_back(this);
            tell();
        }
        ~Binding()
        {
            std::erase(owner.m_bindings, this);
        }
        void tell()
        {
            const auto at = owner.find(connector);
            const bool supported = at != owner.m_panels.end() && at->second.supported;
            const uint32_t mode = supported ? at->second.mode : 0;
            const auto current = std::pair(supported, mode);
            if (announced == current) {
                return;
            }
            if (!announced || announced->first != supported) {
                org_kde_kwin_dpms_send_supported(resource, supported);
            }
            org_kde_kwin_dpms_send_mode(resource, mode);
            org_kde_kwin_dpms_send_done(resource);
            announced = current;
        }
        void set(uint32_t mode)
        {
            if (mode > ORG_KDE_KWIN_DPMS_MODE_OFF) {
                return;
            }
            const auto at = owner.find(connector);
            if (at != owner.m_panels.end() && at->second.supported) {
                kdp::screens::set_power(owner.m_engine.channel(), owner.m_id, at->first, mode);
                owner.m_engine.flush();
            }
        }

        wl_resource *resource;
        Power &owner;
        std::string connector;
        std::optional<std::pair<bool, uint32_t>> announced;
    };

    std::map<uint32_t, Panel>::const_iterator find(const std::string &connector) const
    {
        return std::ranges::find_if(m_panels, [&](const auto &entry) { return entry.second.connector == connector; });
    }

    static void get(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *resource)
    {
        auto &owner = *from<Power>(manager);
        const auto *output = from<Output>(resource);
        static const struct org_kde_kwin_dpms_interface calls{on<&Binding::set>, letGo};
        make<Binding>(client, org_kde_kwin_dpms_interface, &calls, 1, id, owner, output ? output->monitor().connector : std::string{});
    }

    void screen(uint32_t id, std::string_view connector, std::string_view, std::string_view, std::span<const std::byte>, uint32_t,
                uint32_t, uint32_t) override
    {
        m_panels[id].connector = connector;
    }
    void mode(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void state(uint32_t, uint32_t, uint32_t, int32_t, int32_t, float, uint32_t, float, uint32_t) override {}
    void gone(uint32_t id) override { m_panels.erase(id); }
    void light(uint32_t, float) override {}
    void turned(uint32_t, uint32_t) override {}
    void applied(uint32_t, uint32_t) override {}
    void power(uint32_t id, uint32_t mode, uint32_t supported) override
    {
        if (const auto at = m_panels.find(id); at != m_panels.end()) {
            at->second.mode = mode;
            at->second.supported = supported;
        }
    }
    void done() override
    {
        for (const auto binding : m_bindings) {
            binding->tell();
        }
    }
    static void destroy(wl_listener *listener, void *)
    {
        auto *owner = reinterpret_cast<Destroy *>(listener)->owner;
        owner->m_engine.destroy(owner->m_id);
        delete owner;
    }

    struct Destroy {
        wl_listener listener;
        Power *owner;
    };
    kdp::Display &m_engine;
    uint32_t m_id;
    Destroy m_gone{{{}, destroy}, this};
    std::map<uint32_t, Panel> m_panels;
    std::vector<Binding *> m_bindings;
};
}

void announceDpms(wl_display *display, kdp::Display &engine)
{
    new Power(display, engine);
}
}
