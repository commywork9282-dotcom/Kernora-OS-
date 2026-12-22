// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"
#include "../geometry.h"

#include <memory>

namespace kengine
{
inline constexpr float arrowPictureScale = 4;
inline constexpr Point arrowHotSpot{3, 2};

std::shared_ptr<Buffer> arrowPicture();
}
