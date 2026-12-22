// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../settings.h"
#include "theatre.h"

namespace kengine::effects
{
Props taste();
bool pinnedIn(const Settings &applets, const std::vector<std::string> &names);
std::optional<Color> colourOf(std::string_view text);
}
