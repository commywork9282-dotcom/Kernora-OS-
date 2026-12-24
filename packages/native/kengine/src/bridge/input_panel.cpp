// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_method.h"
#include "bridge.h"
#include "surface.h"

#include <input-method-unstable-v1-server.h>

#include <algorithm>
#include <tuple>

namespace bridge
{
class InputPanel final : public Role, private kdp::WindowEvents
{
public:
    InputPanel(wl_resource *, InputMethod &method, Surface &surface)
        : m_method(method), m_client(surface.client()), m_surface(surface.link())
    {
        surface.setRole(this);
        m_method.m_panels.push_back(this);
    }

    ~InputPanel() override
    {
        shut();
        if (m_surface && m_surface->role() == this) {
            m_surface->setRole(nullptr);
        }
        std::erase(m_method.m_panels, this);
    }

    void toplevel(wl_resource *output, uint32_t position)
    {
        if (position != ZWP_INPUT_PANEL_SURFACE_V1_POSITION_CENTER_BOTTOM) {
            return;
        }
        const auto *screen = from<Output>(output);
        m_output = screen ? screen->screen().name : 0;
        m_overlay = false;
        m_positioned = true;
        applied();
    }

    void overlay()
    {
        m_output = 0;
        m_overlay = true;
        m_positioned = true;
        applied();
    }

    void applied() override
    {
        m_allowed = m_allowed || m_method.m_touching;
        const bool wanted = m_overlay ? !m_method.m_protected : m_allowed && m_method.m_show;
        if (!m_surface || !m_surface->content() || !m_positioned || !wanted) {
            shut();
            return;
        }
        auto &channel = m_client.channel();
        if (!m_window) {
            m_window = m_client.display().allocate_id(kdp::ObjectType::window);
            if (!m_window) {
                return;
            }
            m_client.display().listen(m_window, static_cast<kdp::WindowEvents *>(this));
            kdp::connection::create_window(channel, Client::home, m_window, m_surface->node(), 16);
            kdp::window::set_manner(channel, m_window, 17, 0);
            kdp::window::set_level(channel, m_window, 8);
            kdp::window::set_keys(channel, m_window, 0);
            kdp::window::set_hints(channel, m_window, 3);
        }
        const auto size = m_surface->size();
        const auto [output, edges, left, top] = placement(size);
        const auto place = std::tuple{output, edges, left, top};
        if (size != m_size || place != m_lastPlace) {
            m_size = size;
            m_lastPlace = place;
            kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_surface->node(), size.width, size.height);
            kdp::window::set_dock(channel, m_window, output, edges, size.width, size.height, left, top, 0, 0, 0);
            m_client.commit({}, false);
        }
        m_method.report();
    }

    bool mayCommit(bool) override { return true; }
    bool waits() const override { return false; }
    bool hidden() const override { return !m_window; }
    uint32_t window() const override { return m_window; }
    void surfaceGone() override { shut(); }

private:
    std::tuple<uint32_t, uint32_t, float, float> placement(Extent size) const
    {
        if (m_overlay) {
            if (auto caret = m_method.caretPosition()) {
                for (const auto &output : m_client.bridge().screens().outputs()) {
                    const auto &screen = output->screen();
                    const float x = caret->first - screen.x;
                    const float y = caret->second - screen.y;
                    if (x >= 0 && y >= 0 && x < screen.width && y < screen.height) {
                        return {screen.name, 3, std::min(x, std::max(0.0f, screen.width - size.width)),
                                std::min(y, std::max(0.0f, screen.height - size.height))};
                    }
                }
            }
        }
        return {m_output, 8, 0, 0};
    }

    void shut()
    {
        if (m_window) {
            m_client.display().destroy(std::exchange(m_window, 0));
            m_size = {};
        }
    }

    void configure(uint32_t serial, float, float, uint32_t, float scale) override
    {
        if (m_window && m_surface) {
            m_surface->prefer(scale);
            kdp::window::ack_configure(m_client.channel(), m_window, serial);
            const auto size = m_surface->size();
            kdp::transaction::set_size(m_client.change(), m_client.transaction(), m_surface->node(), size.width, size.height);
            m_client.commit({}, false);
        }
    }

    void close() override { shut(); }
    void kill() override { m_client.kill(); }
    void placed(float, float) override {}
    void screens(uint32_t home, uint32_t main, std::span<const std::byte> all) override
    {
        if (m_surface) {
            m_surface->setScreens(Whereabouts::of(home, main, all));
        }
    }
    void bounds(float, float) override {}
    void place(float, float) override {}
    void borders(float, float, float, float) override {}
    void number(uint32_t) override {}

    InputMethod &m_method;
    Client &m_client;
    Link<Surface> m_surface;
    Extent m_size;
    uint32_t m_window = 0;
    uint32_t m_output = 0;
    std::tuple<uint32_t, uint32_t, float, float> m_lastPlace;
    bool m_positioned = false;
    bool m_allowed = false;
    bool m_overlay = false;
};

bool InputMethod::panelVisible() const
{
    return m_show && std::ranges::any_of(m_panels, [](const InputPanel *panel) { return !panel->hidden(); });
}

void InputMethod::syncPanels()
{
    for (auto *panel : m_panels) {
        panel->applied();
    }
}

void announceInputPanel(Bridge &bridge)
{
    static const struct zwp_input_panel_surface_v1_interface surfaceCalls{
        .set_toplevel = on<&InputPanel::toplevel>,
        .set_overlay_panel = on<&InputPanel::overlay>,
    };
    static const struct zwp_input_panel_v1_interface calls{
        .get_input_panel_surface = [](wl_client *client, wl_resource *panel, uint32_t id, wl_resource *target) {
            auto &method = *from<InputMethod>(panel);
            auto &surface = *from<Surface>(target);
            if (method.m_panels.size() >= 8) {
                wl_resource_post_no_memory(panel);
                return;
            }
            if (!method.allows(client) || surface.role() || !surface.take(RoleKind::InputPanel)) {
                wl_resource_post_error(panel, WL_DISPLAY_ERROR_INVALID_METHOD, "input panel surface already has a role");
                return;
            }
            make<InputPanel>(client, zwp_input_panel_surface_v1_interface, &surfaceCalls, 1, id, method, surface);
        },
    };
    wl_global_create(bridge.wayland(), &zwp_input_panel_v1_interface, 1, &bridge.inputMethod(),
                     [](wl_client *client, void *data, uint32_t, uint32_t id) {
        if (static_cast<InputMethod *>(data)->allows(client)) {
            makePlain(client, zwp_input_panel_v1_interface, &calls, 1, id, data);
        }
    });
}
}
