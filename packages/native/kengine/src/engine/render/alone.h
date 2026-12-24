// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"

#include <memory>

namespace kengine
{
std::shared_ptr<Buffer> aloneOn(const Frame &frame, int width, int height);
}
