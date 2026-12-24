// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desktop.h"

namespace kengine
{
inline constexpr float unlimited = 1 << 18;

inline bool special(WindowType type)
{
    return type == WindowType::Desktop || type == WindowType::Dock || type == WindowType::Splash || type == WindowType::Notification
        || type == WindowType::CriticalNotification || type == WindowType::OnScreenDisplay;
}

inline bool holds(const Rect &outer, const Rect &inner)
{
    constexpr float loose = 0.01f;
    return !outer.empty() && !inner.empty() && outer.x <= inner.x + loose && outer.y <= inner.y + loose && outer.right() >= inner.right() - loose
        && outer.bottom() >= inner.bottom() - loose;
}

struct Anchor {
    uint32_t edges = 0;
    Rect start;
    uint32_t serial = 0;

    Point placeOf(Size size) const
    {
        return {edges & LeftEdge ? start.right() - size.width : start.x, edges & TopEdge ? start.bottom() - size.height : start.y};
    }
};

struct Desktop::Window {
    WindowId id = 0;
    WindowOwner *owner = nullptr;
    uint32_t object = 0;
    LayerId root = 0;
    LayerId frame = 0;
    WindowKind kind = WindowKind::Normal;
    std::optional<Dock> dock;
    uint32_t level = NormalLevel;
    Keys keys = Keys::Always;
    uint32_t hints = 0;
    std::optional<Point> spot;
    std::optional<AskedPlace> sought;
    Size natural;
    bool fitted = false;
    Point offset;
    Size told;
    bool listed = false;
    int32_t order = -1;
    std::optional<Placement> placement;
    bool grabs = false;
    bool shown = false;
    bool dismissed = false;
    WindowId parent = 0;
    std::string token;
    std::string joined;
    Point at;
    uint32_t states = 0;
    uint32_t tile = 0;
    Rect normal;
    uint32_t pulls = 0;
    Size least{1, 1};
    Size most{unlimited, unlimited};
    uint32_t sent = 0;
    uint32_t seen = 0;
    std::optional<Anchor> next;
    uint32_t gravity = 0;
    bool framed = false;
    bool bare = false;
    LayerId bar = 0;
    Borders borders;
    std::optional<std::pair<uint32_t, Borders>> nextBorders;
    std::optional<Nanoseconds> awaited;
    std::optional<Size> wanted;
    Size asked;
    std::optional<Anchor> anchor;
    std::string title;
    std::string app;
    std::string givenApp;
    std::optional<WindowClass> identity;
    Rulings rulings;
    bool ruled = false;
    bool invited = false;
    uint32_t lastInput = 0;
    uint32_t usedAt = 0;
    std::optional<bool> suits;
    float scale = 1;
    std::optional<bool> lit;
    std::optional<Looks> looks;
    Size covers;
    Size whole;
    WindowIcon icon;
    WindowIcon taskIcon;
    std::string taskTitle;
    bool responding = true;
    std::string colours;
    std::string shortcut;
    Remembered remembered;
    std::optional<Point> contentPlace;
    WindowType type = WindowType::Normal;
    uint32_t traits = 0;
    mutable std::optional<std::string> program;
    std::optional<uint32_t> named;
    float opacity = 1;
    std::optional<std::pair<LayerId, Rect>> kept;
    std::vector<std::string> desktops;
    LayerId attachment = 0;
    LayerId slideLayer = 0;
    LayerId slideCopyLayer = 0;
    LayerId slideCopy = 0;

    uint32_t process() const
    {
        return named ? *named : owner ? owner->process() : 0;
    }
    bool popup() const
    {
        return kind == WindowKind::Popup;
    }
};
}
