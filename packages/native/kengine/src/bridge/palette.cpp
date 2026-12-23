// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette.h"

#include "resource.h"
#include "surface.h"
#include "text.h"

#include <server-decoration-palette-server.h>
#include <wayland-server-core.h>

namespace bridge
{
namespace
{
class Palette final : public Linked<Palette>
{
public:
    Palette(wl_resource *, Surface &surface)
        : Linked(this)
        , m_surface(surface.link())
    {
    }
    ~Palette()
    {
        if (m_surface) {
            m_surface->setColours({});
        }
    }
    void set_palette(const char *palette)
    {
        if (m_surface) {
            m_surface->setColours(cleaned(palette ? palette : ""));
        }
    }

private:
    Link<Surface> m_surface;
};

const struct org_kde_kwin_server_decoration_palette_interface paletteCalls = {
    .set_palette = on<&Palette::set_palette>,
    .release = letGo,
};

const struct org_kde_kwin_server_decoration_palette_manager_interface managerCalls = {
    .create =
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface) {
            Surface *wanted = from<Surface>(surface);
            if (!wanted) {
                wl_resource_post_error(manager, 0, "invalid surface");
                return;
            }
            make<Palette>(client, org_kde_kwin_server_decoration_palette_interface, &paletteCalls, wl_resource_get_version(manager), id, *wanted);
        },
};
}

void announcePalette(wl_display *display)
{
    wl_global_create(display, &org_kde_kwin_server_decoration_palette_manager_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, org_kde_kwin_server_decoration_palette_manager_interface, &managerCalls, static_cast<int>(version), id);
    });
}
}
