// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../motion.h"

#include <map>
#include <string>
#include <string_view>

namespace kengine
{
inline constexpr Nanoseconds activationLifetime = 10000000000;
uint32_t activationTimestamp();

class ActivationTokens
{
public:
    std::string issue(Nanoseconds now, bool authorized);
    bool consume(Nanoseconds now, std::string_view token);

private:
    std::map<std::string, Nanoseconds, std::less<>> m_live;
};
}
