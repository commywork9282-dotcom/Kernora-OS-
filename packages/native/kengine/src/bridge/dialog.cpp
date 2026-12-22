// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dialog.h"

#include "resource.h"

#include <xdg-dialog-v1-server.h>

namespace bridge
{
namespace
{
class Dialog
{
public:
    Dialog(wl_resource *, wl_resource *toplevel)
    {
        m_toplevel.notify = toplevelGone;
        wl_resource_add_destroy_listener(toplevel, &m_toplevel);
    }
    ~Dialog()
    {
        wl_list_remove(&m_toplevel.link);
    }
    void setModal()
    {
        m_modal = !wl_list_empty(&m_toplevel.link);
    }
    void unsetModal()
    {
        m_modal = false;
    }
    static void toplevelGone(wl_listener *listener, void *)
    {
        Dialog *dialog = wl_container_of(listener, dialog, m_toplevel);
        wl_list_remove(&listener->link);
        wl_list_init(&listener->link);
        dialog->unsetModal();
    }

private:
    wl_listener m_toplevel{};
    bool m_modal = false;
};

void getDialog(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *toplevel)
{
    if (wl_resource_get_destroy_listener(toplevel, Dialog::toplevelGone)) {
        wl_resource_post_error(manager, XDG_WM_DIALOG_V1_ERROR_ALREADY_USED, "the toplevel already has a dialog object");
        return;
    }
    static const struct xdg_dialog_v1_interface calls{letGo, on<&Dialog::setModal>, on<&Dialog::unsetModal>};
    make<Dialog>(client, xdg_dialog_v1_interface, &calls, 1, id, toplevel);
}
}

void announceDialog(wl_display *display)
{
    static const struct xdg_wm_dialog_v1_interface calls{letGo, getDialog};
    wl_global_create(display, &xdg_wm_dialog_v1_interface, 1, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, xdg_wm_dialog_v1_interface, &calls, static_cast<int>(version), id);
    });
}
}
