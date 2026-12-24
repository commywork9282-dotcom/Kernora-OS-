// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace bridge
{
enum WindowKind : uint32_t {
    NormalKind,
    DesktopKind,
    DockKind,
    ToolbarKind,
    MenuKind,
    DialogKind,
    UtilityKind,
    SplashKind,
    DropdownMenuKind,
    PopupMenuKind,
    TooltipKind,
    NotificationKind,
    ComboBoxKind,
    DragIconKind,
    OnScreenDisplayKind,
    CriticalNotificationKind,
    AppletPopupKind,
};

inline constexpr uint32_t notResponding = 262144;

inline constexpr uint32_t modalTrait = 1;
inline constexpr uint32_t unmanagedTrait = 2;
inline constexpr uint32_t asideTrait = 4;
inline constexpr uint32_t exactTrait = 8;
inline constexpr uint32_t classedTrait = 16;
}
