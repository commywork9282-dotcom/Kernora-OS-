/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "client.h"

#include <cstdint>

namespace demo {

constexpr uint32_t xrgb8888 = 0x34325258;

void paint_picture(kdp::ShmBuffer &buffer, uint32_t width, uint32_t height);

}
