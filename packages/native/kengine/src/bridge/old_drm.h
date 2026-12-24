// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

struct wl_display;

namespace bridge
{
void announceOldDrm(wl_display *display, uint64_t device);
}
