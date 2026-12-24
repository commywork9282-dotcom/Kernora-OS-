// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "text.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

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

uint32_t meaning(std::string_view letter)
{
    const uint8_t first = static_cast<uint8_t>(letter[0]);
    uint32_t value = letter.size() == 1 ? first : first & (0x7f >> letter.size());
    for (const char next : letter.substr(1)) {
        value = value << 6 | (static_cast<uint8_t>(next) & 0x3f);
    }
    return value;
}

struct Range {
    uint32_t first;
    uint32_t last;
};

template<size_t count>
bool among(const std::array<Range, count> &ranges, uint32_t value)
{
    return std::ranges::any_of(ranges, [value](const Range &range) {
        return value >= range.first && value <= range.last;
    });
}

constexpr std::array spaces{Range{0x09, 0x0d}, Range{0x20, 0x20}, Range{0x85, 0x85}, Range{0xa0, 0xa0}, Range{0x1680, 0x1680}, Range{0x2000, 0x200a},
                            Range{0x2028, 0x2029}, Range{0x202f, 0x202f}, Range{0x205f, 0x205f}, Range{0x3000, 0x3000}};
constexpr std::array unprintable{Range{0x00, 0x1f}, Range{0x7f, 0x9f}, Range{0xad, 0xad}, Range{0x600, 0x605}, Range{0x61c, 0x61c}, Range{0x6dd, 0x6dd},
                                 Range{0x70f, 0x70f}, Range{0x890, 0x891}, Range{0x8e2, 0x8e2}, Range{0x180e, 0x180e}, Range{0x200b, 0x200f},
                                 Range{0x202a, 0x202e}, Range{0x2060, 0x206f}, Range{0xe000, 0xf8ff}, Range{0xfdd0, 0xfdef}, Range{0xfeff, 0xfeff},
                                 Range{0xfff0, 0xfffb}, Range{0xfffe, 0xffff}, Range{0x110bd, 0x110bd}, Range{0x110cd, 0x110cd},
                                 Range{0x13430, 0x1343f}, Range{0x1bca0, 0x1bca3}, Range{0x1d173, 0x1d17a}, Range{0xe0000, 0xe00ff},
                                 Range{0xf0000, 0x10ffff}};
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

std::string oneLine(std::string_view text)
{
    std::string line;
    bool gap = false;
    while (!text.empty()) {
        const size_t length = letter(text);
        if (length == 0) {
            break;
        }
        const std::string_view next = text.substr(0, length);
        text.remove_prefix(length);
        if (among(spaces, meaning(next))) {
            gap = !line.empty();
            continue;
        }
        if (std::exchange(gap, false)) {
            line += ' ';
        }
        line += next;
    }
    return line;
}

std::string printable(std::string_view text)
{
    std::string kept;
    while (!text.empty()) {
        const size_t length = letter(text);
        if (length == 0) {
            break;
        }
        if (const std::string_view next = text.substr(0, length); !among(unprintable, meaning(next))) {
            kept += next;
        }
        text.remove_prefix(length);
    }
    return kept;
}
}
