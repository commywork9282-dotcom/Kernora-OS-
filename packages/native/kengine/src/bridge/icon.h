// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <span>

struct wl_display;

namespace bridge
{
void announceIcons(wl_display *display);
kdp::UniqueFd iconMemory(std::span<const std::byte> pixels);
}
