// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "surface.h"

namespace bridge
{
class Sync final : public Linked<Sync>
{
public:
    static void announce(wl_display *display, std::unique_ptr<Timelines> timelines);

    Sync(wl_resource *resource, Surface &surface, const Timelines &timelines);
    ~Sync();

    void set_acquire_point(wl_resource *timeline, uint32_t high, uint32_t low);
    void set_release_point(wl_resource *timeline, uint32_t high, uint32_t low);
    bool accept(State &state);

private:
    void set(Point State::*which, wl_resource *timeline, uint32_t high, uint32_t low);

    wl_resource *m_resource;
    Link<Surface> m_surface;
    const Timelines &m_timelines;
};
}
