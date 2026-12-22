// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "activation.h"

#include <array>
#include <chrono>
#include <sys/random.h>

namespace kengine
{
uint32_t activationTimestamp()
{
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string ActivationTokens::issue(Nanoseconds now, bool authorized)
{
    std::erase_if(m_live, [&](const auto &entry) { return entry.second <= now; });
    std::array<unsigned char, 24> bytes;
    if (getrandom(bytes.data(), bytes.size(), GRND_NONBLOCK) != static_cast<ssize_t>(bytes.size())) {
        return {};
    }
    constexpr std::string_view hex = "0123456789abcdef";
    std::string token;
    token.reserve(bytes.size() * 2);
    for (unsigned char byte : bytes) {
        token += hex[byte >> 4];
        token += hex[byte & 15];
    }
    if (authorized && m_live.size() < 4096 && !m_live.emplace(token, now + activationLifetime).second) {
        return {};
    }
    return token;
}

bool ActivationTokens::consume(Nanoseconds now, std::string_view token)
{
    const auto found = m_live.find(token);
    if (found == m_live.end()) {
        return false;
    }
    const auto expires = found->second;
    m_live.erase(found);
    return now < expires;
}
}
