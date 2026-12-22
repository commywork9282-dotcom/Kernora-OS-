// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "frames.h"

#include "surface.h"

#include <server-decoration-server.h>

namespace bridge
{
namespace
{
constexpr uint32_t engineMode = ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_SERVER;

class ServerDecoration
{
public:
    ServerDecoration(wl_resource *resource, Surface &surface)
        : m_resource(resource)
        , m_surface(surface.link())
    {
        request_mode(engineMode);
    }
    ~ServerDecoration()
    {
        if (m_surface) {
            m_surface->setFraming(std::nullopt, &Framing::classic);
        }
    }
    void request_mode(uint32_t mode)
    {
        if (mode > engineMode) {
            return;
        }
        if (m_surface) {
            m_surface->setFraming(mode == engineMode, &Framing::classic);
        }
        org_kde_kwin_server_decoration_send_mode(m_resource, mode);
    }

private:
    wl_resource *m_resource;
    Link<Surface> m_surface;
};

const struct org_kde_kwin_server_decoration_interface decorationCalls{
    .release = letGo,
    .request_mode = on<&ServerDecoration::request_mode>,
};

const struct org_kde_kwin_server_decoration_manager_interface managerCalls{
    .create =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface) {
            make<ServerDecoration>(client, org_kde_kwin_server_decoration_interface, &decorationCalls, wl_resource_get_version(manager), id, *from<Surface>(surface));
        },
};
}

void announceFrames(wl_display *display)
{
    wl_global_create(display, &org_kde_kwin_server_decoration_manager_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        if (wl_resource *manager = makePlain(client, org_kde_kwin_server_decoration_manager_interface, &managerCalls, static_cast<int>(version), id)) {
            org_kde_kwin_server_decoration_manager_send_default_mode(manager, engineMode);
        }
    });
}
}
