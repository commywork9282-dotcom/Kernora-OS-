// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "region.h"
#include "resource.h"
#include "retired.h"

#include <optional>
#include <vector>

namespace bridge
{
class Blur;
class Surface;

struct Pane {
    std::vector<Box> boxes;
    bool marked = false;
    float strength = 1;
    float corner = 0;
    float extent = 0;
    float density = 1;

    static Pane read(const std::vector<Box> &region);
};

class SurfaceBlur
{
public:
    explicit SurfaceBlur(Surface &surface);
    ~SurfaceBlur();

    void stage(Link<Blur> blur);
    void cache();
    void apply();

private:
    struct Glass {
        Box hull;
        Box anchor;
        std::vector<Box> panes;
        float corner = 0;
        float radius = 0;
        float zoom = 1;
        bool operator==(const Glass &) const = default;
    };

    static int late(void *data);
    void stopWaiting();
    Glass glass() const;
    void place();

    Surface &m_surface;
    std::optional<Link<Blur>> m_pending;
    std::optional<Link<Blur>> m_cached;
    std::optional<Pane> m_pane;
    std::optional<Glass> m_shown;
    wl_event_source *m_timer = nullptr;
    float m_depth = 0;
    uint32_t m_hull = 0;
    uint32_t m_glass = 0;
};

class BlurManager
{
public:
    void announce(wl_display *display);
    void retire();
    void clear();

private:
    wl_global *m_global = nullptr;
    Retired m_retired;
};
}
