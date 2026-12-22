// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct wl_display;
struct wl_resource;

namespace bridge
{
void announceShortcutInhibit(wl_display *display);
void shortcutInhibitActive(wl_resource *resource);
}
