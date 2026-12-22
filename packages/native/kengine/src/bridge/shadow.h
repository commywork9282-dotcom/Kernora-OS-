// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "image.h"

#include <array>
#include <optional>

namespace bridge
{
class Surface;
class Shadow;

void announceShadow(wl_display *display);

class SurfaceShadow
{
public:
    explicit SurfaceShadow(Surface &surface);
    ~SurfaceShadow();

    enum Side { Left, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, SideCount };
    enum Offset { LeftOffset, TopOffset, RightOffset, BottomOffset };
    struct State {
        const Shadow *owner = nullptr;
        std::array<std::shared_ptr<Image>, SideCount> images;
        std::array<float, 4> offsets{};
    };

    void stage(const State &state);
    void cache();
    bool apply();
    void remove(const Shadow &owner);

private:
    Surface &m_surface;
    std::optional<State> m_pending;
    std::optional<State> m_cached;
    State m_active;
    std::array<uint32_t, SideCount> m_layers{};
    std::array<std::unique_ptr<Copies>, SideCount> m_copies;
    std::array<float, 4> m_geometry{};
};
}
