// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "text.h"

#include <cstdint>

namespace bridge
{
namespace
{
constexpr size_t longest = 4096;
constexpr std::string_view unknown = "\xef\xbf\xbd";

size_t letter(std::string_view text)
{
    const auto byte = [&](size_t at) {
        return static_cast<uint8_t>(text[at]);
    };
    const uint8_t first = byte(0);
    if (first < 0x80) {
        return 1;
    }
    const size_t length = first >= 0xc2 && first <= 0xdf ? 2 : first >= 0xe0 && first <= 0xef ? 3 : first >= 0xf0 && first <= 0xf4 ? 4 : 0;
    if (length == 0 || text.size() < length) {
        return 0;
    }
    for (size_t i = 1; i < length; ++i) {
        if ((byte(i) & 0xc0) != 0x80) {
            return 0;
        }
    }
    const uint8_t second = byte(1);
    const bool wrong = (first == 0xe0 && second < 0xa0) || (first == 0xed && second > 0x9f) || (first == 0xf0 && second < 0x90) || (first == 0xf4 && second > 0x8f);
    return wrong ? 0 : length;
}
}

bool readable(std::string_view text)
{
    while (!text.empty()) {
        const size_t length = letter(text);
        if (length == 0) {
            return false;
        }
        text.remove_prefix(length);
    }
    return true;
}

std::string cleaned(std::string_view text)
{
    std::string clean;
    while (!text.empty()) {
        const size_t length = letter(text);
        const std::string_view next = length ? text.substr(0, length) : unknown;
        if (clean.size() + next.size() > longest) {
            break;
        }
        clean += next;
        text.remove_prefix(length ? length : 1);
    }
    return clean;
}
}
