// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "activation.h"

#include "connection.h"
#include "surface.h"
#include "xdg-activation-v1-server.h"

namespace bridge
{
namespace
{
class Token final : private kdp::ActivationEvents
{
public:
    explicit Token(wl_resource *resource)
        : m_resource(resource)
        , m_client(Client::of(resource))
    {
    }

    ~Token() override
    {
        retire();
    }

    void setSerial(uint32_t serial, wl_resource *)
    {
        if (editable()) {
            m_serial = serial;
        }
    }

    void setApp(const char *app)
    {
        if (editable()) {
            m_app = std::string_view(app).substr(0, 255);
        }
    }

    void setSurface(wl_resource *resource)
    {
        if (editable()) {
            m_origin = from<Surface>(resource)->link();
            m_hadOrigin = true;
        }
    }

    void commit()
    {
        if (!editable()) {
            return;
        }
        m_committed = true;
        m_object = m_client.display().allocate_id(kdp::ObjectType::activation);
        if (!m_object) {
            wl_resource_post_no_memory(m_resource);
            return;
        }
        m_client.display().listen(m_object, static_cast<kdp::ActivationEvents *>(this));
        kdp::connection::create_activation(m_client.channel(), Client::home, m_object,
            m_hadOrigin && !m_origin ? 0 : m_serial, m_origin ? m_origin->node() : 0, m_app);
    }

private:
    bool editable()
    {
        if (m_committed) {
            wl_resource_post_error(m_resource, XDG_ACTIVATION_TOKEN_V1_ERROR_ALREADY_USED, "activation token already committed");
        }
        return !m_committed;
    }

    void token(std::string_view value) override
    {
        const std::string owned(value);
        xdg_activation_token_v1_send_done(m_resource, owned.c_str());
        retire();
    }

    void retire()
    {
        if (m_object) {
            m_client.display().destroy(std::exchange(m_object, 0));
        }
    }

    wl_resource *m_resource;
    Client &m_client;
    Link<Surface> m_origin;
    std::string m_app;
    uint32_t m_serial = 0;
    uint32_t m_object = 0;
    bool m_committed = false;
    bool m_hadOrigin = false;
};

const struct xdg_activation_token_v1_interface tokenCalls{
    .set_serial = on<&Token::setSerial>,
    .set_app_id = on<&Token::setApp>,
    .set_surface = on<&Token::setSurface>,
    .commit = on<&Token::commit>,
    .destroy = letGo,
};

const struct xdg_activation_v1_interface calls{
    .destroy = letGo,
    .get_activation_token = [](wl_client *client, wl_resource *, uint32_t id) {
        make<Token>(client, xdg_activation_token_v1_interface, &tokenCalls, 1, id);
    },
    .activate = [](wl_client *client, wl_resource *, const char *token, wl_resource *surface) {
        auto *target = from<Surface>(surface);
        kdp::connection::activate_layer(Client::of(client).channel(), Client::home, target->node(), token);
    },
};
}

void announceActivation(wl_display *display)
{
    wl_global_create(display, &xdg_activation_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t, uint32_t id) {
        makePlain(client, xdg_activation_v1_interface, &calls, 1, id);
    });
}
}
