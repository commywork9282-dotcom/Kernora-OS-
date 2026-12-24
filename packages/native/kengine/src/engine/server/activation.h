// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

namespace kengine
{
struct ActivationToken {
    std::string text;
    std::string app;
    uint32_t owner = 0;
    uint32_t serial = 0;
    bool trusted = false;
};

inline constexpr uint32_t noUserTime = UINT32_MAX;

struct UserTime {
    uint32_t used = noUserTime;
    uint32_t created = noUserTime;
};

uint32_t activationTimestamp();
std::string activationText();
}
