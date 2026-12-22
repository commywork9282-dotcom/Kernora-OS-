// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "region.h"
#include "resource.h"

#include <optional>
#include <utility>
#include <vector>

namespace bridge
{
class Surface;

void announcePointerExtensions(wl_display *display);

class PointerConstraint
{
public:
    PointerConstraint(wl_resource *resource, Surface &surface, uint32_t number, bool lock, uint32_t lifetime, wl_resource *region);
    ~PointerConstraint();

    void setRegion(wl_resource *region);
    void setHint(wl_fixed_t x, wl_fixed_t y);
    void cache();
    void apply(bool geometryChanged, bool commitCached = true);
    void state(bool active);

private:
    using Area = std::optional<std::vector<Box>>;
    using Hint = std::pair<wl_fixed_t, wl_fixed_t>;

    static Area copyRegion(wl_resource *region);
    std::vector<float> rectangles() const;

    wl_resource *m_resource;
    Link<Surface> m_surface;
    uint32_t m_number;
    bool m_lock;
    bool m_persistent;
    bool m_defunct = false;
    Area m_region;
    std::optional<Area> m_pendingRegion;
    std::optional<Area> m_cachedRegion;
    std::optional<Hint> m_hint;
    std::optional<Hint> m_pendingHint;
    std::optional<Hint> m_cachedHint;
};
}
