// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "drag.h"

namespace bridge
{
class ToplevelDrag final : public Linked<ToplevelDrag>
{
public:
    ToplevelDrag(wl_resource *resource, DragSource &source);
    void destroy();
    void attach(wl_resource *toplevel, int32_t x, int32_t y);
    void started();
    void ended();
    void sourceGone();

private:
    wl_resource *m_resource;
    DragSource *m_source;
    Link<Surface> m_surface;
    int32_t m_x = 0;
    int32_t m_y = 0;
    bool m_ended = false;
    bool m_started = false;
};

DragSource *dragSourceForToplevel(wl_resource *source);
void assignToplevelDrag(wl_resource *source, ToplevelDrag &drag);
void announceToplevelDrag(wl_display *display);
}
