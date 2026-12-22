// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "../settings.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kdengine
{
struct Ornament {
    bool on = false;
    Looks looks;
    Nanoseconds blend = 250000000;
    std::vector<std::string> excluded;

    static Ornament read(const Settings &settings);
    bool suits(std::string_view program, std::string_view app, std::string_view title) const;
};

std::vector<bool> inRows(const std::vector<Rect> &windows, const Rect &room);
bool fills(const Rect &window, const Rect &room);
std::string programOf(uint32_t process);
}
