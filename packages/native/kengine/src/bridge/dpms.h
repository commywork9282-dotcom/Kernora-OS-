// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct wl_display;
namespace kdp { class Display; }

namespace bridge
{
void announceDpms(wl_display *display, kdp::Display &engine);
}
