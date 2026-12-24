// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "edid.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace kengine
{
namespace
{
std::uint32_t little16(std::span<const std::uint8_t> data, std::size_t at)
{
    return static_cast<std::uint32_t>(data[at]) | (static_cast<std::uint32_t>(data[at + 1]) << 8);
}

std::uint32_t little32(std::span<const std::uint8_t> data, std::size_t at)
{
    return static_cast<std::uint32_t>(data[at]) | (static_cast<std::uint32_t>(data[at + 1]) << 8) | (static_cast<std::uint32_t>(data[at + 2]) << 16) | (static_cast<std::uint32_t>(data[at + 3]) << 24);
}

std::string hex(std::uint32_t value, int digits)
{
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "0x%0*X", digits, static_cast<unsigned>(value));
    return buffer;
}

std::string descriptorText(std::span<const std::uint8_t> data, std::size_t at)
{
    std::string text;
    for (std::size_t i = at + 5; i < at + 18; ++i) {
        if (data[i] == 0x0A) {
            break;
        }
        if (data[i] >= 0x20 && data[i] <= 0x7E) {
            text.push_back(static_cast<char>(data[i]));
        }
    }
    std::size_t first = 0;
    std::size_t last = text.size();
    while (first < last && text[first] == ' ') {
        ++first;
    }
    while (last > first && text[last - 1] == ' ') {
        --last;
    }
    return text.substr(first, last - first);
}

bool sameSize(int pixelsAcross, int pixelsAlong, int millimetresAcross, int millimetresAlong)
{
    if (pixelsAlong == 0 || millimetresAlong == 0) {
        return false;
    }
    const double first = static_cast<double>(millimetresAcross) / static_cast<double>(millimetresAlong);
    const double second = static_cast<double>(pixelsAcross) / static_cast<double>(pixelsAlong);
    const double delta = first > second ? first - second : second - first;
    return delta <= 0.1;
}

std::uint32_t rotateLeft(std::uint32_t value, unsigned count)
{
    return (value << count) | (value >> (32 - count));
}

const std::array<std::uint32_t, 64> shifts{
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

const std::array<std::uint32_t, 64> sums{
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
}

std::string md5(std::span<const std::uint8_t> data)
{
    std::vector<std::uint8_t> bytes(data.begin(), data.end());
    const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8;
    bytes.push_back(0x80);
    while (bytes.size() % 64 != 56) {
        bytes.push_back(0);
    }
    for (int i = 0; i < 8; ++i) {
        bytes.push_back(static_cast<std::uint8_t>((bits >> (8 * i)) & 0xFF));
    }
    std::uint32_t a0 = 0x67452301;
    std::uint32_t b0 = 0xefcdab89;
    std::uint32_t c0 = 0x98badcfe;
    std::uint32_t d0 = 0x10325476;
    for (std::size_t offset = 0; offset < bytes.size(); offset += 64) {
        std::uint32_t words[16];
        for (int i = 0; i < 16; ++i) {
            const std::size_t at = offset + static_cast<std::size_t>(i) * 4;
            words[i] = static_cast<std::uint32_t>(bytes[at]) | (static_cast<std::uint32_t>(bytes[at + 1]) << 8) | (static_cast<std::uint32_t>(bytes[at + 2]) << 16) | (static_cast<std::uint32_t>(bytes[at + 3]) << 24);
        }
        std::uint32_t a = a0;
        std::uint32_t b = b0;
        std::uint32_t c = c0;
        std::uint32_t d = d0;
        for (std::uint32_t round = 0; round < 64; ++round) {
            std::uint32_t f = 0;
            std::uint32_t g = 0;
            if (round < 16) {
                f = (b & c) | (~b & d);
                g = round;
            } else if (round < 32) {
                f = (d & b) | (~d & c);
                g = (5 * round + 1) % 16;
            } else if (round < 48) {
                f = b ^ c ^ d;
                g = (3 * round + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                g = (7 * round) % 16;
            }
            f = f + a + sums[round] + words[g];
            a = d;
            d = c;
            c = b;
            b = b + rotateLeft(f, shifts[round]);
        }
        a0 += a;
        b0 += b;
        c0 += c;
        d0 += d;
    }
    const std::uint32_t state[4]{a0, b0, c0, d0};
    static const char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(32);
    for (const std::uint32_t word : state) {
        for (int i = 0; i < 4; ++i) {
            const std::uint8_t byte = static_cast<std::uint8_t>((word >> (8 * i)) & 0xFF);
            result.push_back(digits[byte >> 4]);
            result.push_back(digits[byte & 0x0F]);
        }
    }
    return result;
}

std::array<std::uint8_t, 20> sha1(std::span<const std::uint8_t> data)
{
    std::vector<std::uint8_t> bytes(data.begin(), data.end());
    const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8;
    bytes.push_back(0x80);
    while (bytes.size() % 64 != 56) {
        bytes.push_back(0);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<std::uint8_t>(bits >> shift));
    }
    std::array<std::uint32_t, 5> state{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    for (std::size_t offset = 0; offset < bytes.size(); offset += 64) {
        std::array<std::uint32_t, 80> words{};
        for (std::size_t i = 0; i < 64; ++i) {
            words[i / 4] = words[i / 4] << 8 | bytes[offset + i];
        }
        for (std::size_t i = 16; i < words.size(); ++i) {
            words[i] = rotateLeft(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
        }
        auto [a, b, c, d, e] = state;
        for (std::size_t round = 0; round < words.size(); ++round) {
            const std::uint32_t mixed = round < 20 ? ((b & c) | (~b & d)) + 0x5a827999
                                      : round < 40 ? (b ^ c ^ d) + 0x6ed9eba1
                                      : round < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdc
                                                   : (b ^ c ^ d) + 0xca62c1d6;
            const std::uint32_t next = rotateLeft(a, 5) + mixed + e + words[round];
            e = d;
            d = c;
            c = rotateLeft(b, 30);
            b = a;
            a = next;
        }
        state = {state[0] + a, state[1] + b, state[2] + c, state[3] + d, state[4] + e};
    }
    std::array<std::uint8_t, 20> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        result[i] = static_cast<std::uint8_t>(state[i / 4] >> (24 - 8 * (i % 4)));
    }
    return result;
}

std::string modelOf(const std::string &connector, const std::optional<Edid> &edid, const std::string &nameless)
{
    const bool numbered = edid && !edid->serial.empty();
    const std::string &name = edid && !edid->model.empty() ? edid->model : numbered ? edid->serial : nameless;
    return numbered ? name : connector + "-" + name;
}

std::string screenCode(const std::string &connector, const std::string &model, const std::optional<Edid> &edid)
{
    std::vector<std::uint8_t> bytes{0x68, 0xc2, 0x3e, 0xb4, 0xf9, 0xd1, 0x5f, 0x6d, 0xbb, 0xb7, 0x28, 0x55, 0xe6, 0x67, 0x32, 0x14};
    for (const std::string &text : {connector + ':', (edid ? edid->note : std::string()) + ':', model + ':', edid ? edid->serial : std::string()}) {
        bytes.insert(bytes.end(), text.begin(), text.end());
    }
    auto code = sha1(bytes);
    code[6] = (code[6] & 0x0f) | 0x50;
    code[8] = (code[8] & 0x3f) | 0x80;
    std::string text;
    for (std::size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            text += '-';
        }
        text += "0123456789abcdef"[code[i] >> 4];
        text += "0123456789abcdef"[code[i] & 15];
    }
    return text;
}

std::optional<Edid> Edid::read(std::span<const std::uint8_t> data)
{
    if (data.size() < 128) {
        return std::nullopt;
    }
    const std::array<std::uint8_t, 8> header{0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    for (std::size_t i = 0; i < header.size(); ++i) {
        if (data[i] != header[i]) {
            return std::nullopt;
        }
    }
    Edid result;
    const std::uint32_t makerCode = (static_cast<std::uint32_t>(data[8]) << 8) | data[9];
    result.maker.push_back(static_cast<char>('A' + ((makerCode >> 10) & 0x1F) - 1));
    result.maker.push_back(static_cast<char>('A' + ((makerCode >> 5) & 0x1F) - 1));
    result.maker.push_back(static_cast<char>('A' + (makerCode & 0x1F) - 1));
    result.product = little16(data, 10);
    result.number = little32(data, 12);
    if (data[16] == 0xFF) {
        result.modelYear = 1990u + data[17];
    } else {
        result.week = data[16] > 54 ? 0 : data[16];
        result.year = 1990u + data[17];
    }
    result.millimetresWide = 10 * data[21];
    result.millimetresHigh = 10 * data[22];
    bool foundTiming = false;
    std::string noteText;
    std::string modelText;
    std::string serialText;
    for (std::size_t at : {std::size_t{54}, std::size_t{72}, std::size_t{90}, std::size_t{108}}) {
        if (data[at] != 0 || data[at + 1] != 0) {
            if (!foundTiming) {
                const int pixelsAcross = data[at + 2] | ((data[at + 4] & 0xF0) << 4);
                const int pixelsAlong = data[at + 5] | ((data[at + 7] & 0xF0) << 4);
                const int millimetresAcross = data[at + 12] | ((data[at + 14] & 0xF0) << 4);
                const int millimetresAlong = data[at + 13] | ((data[at + 14] & 0x0F) << 8);
                if (pixelsAcross != 0 && pixelsAlong != 0 && millimetresAcross != 0 && millimetresAlong != 0 && sameSize(pixelsAcross, pixelsAlong, millimetresAcross, millimetresAlong)) {
                    result.millimetresWide = millimetresAcross;
                    result.millimetresHigh = millimetresAlong;
                    foundTiming = true;
                }
            }
        } else if (data[at + 3] == 0xFC && modelText.empty()) {
            modelText = descriptorText(data, at);
        } else if (data[at + 3] == 0xFE && noteText.empty()) {
            noteText = descriptorText(data, at);
        } else if (data[at + 3] == 0xFF && serialText.empty()) {
            serialText = descriptorText(data, at);
        }
    }
    result.model = !modelText.empty() ? modelText : (result.product != 0 ? hex(result.product, 4) : "");
    result.serial = !serialText.empty() ? serialText : (result.number != 0 ? hex(result.number, 8) : "");
    result.note = !noteText.empty() ? noteText : result.maker;
    return result;
}

std::string Edid::identifier() const
{
    std::ostringstream out;
    out << maker << ' ' << product << ' ' << number << ' ' << week << ' ' << year << ' ' << modelYear;
    return out.str();
}

std::string Edid::vendor(std::istream &pnpIds) const
{
    std::string line;
    while (std::getline(pnpIds, line)) {
        if (line.size() < 4 || line[3] != '\t' || line.compare(0, 3, maker) != 0) {
            continue;
        }
        std::string name = line.substr(4);
        std::size_t first = 0;
        std::size_t last = name.size();
        const auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; };
        while (first < last && isSpace(static_cast<unsigned char>(name[first]))) {
            ++first;
        }
        while (last > first && isSpace(static_cast<unsigned char>(name[last - 1]))) {
            --last;
        }
        return name.substr(first, last - first);
    }
    return note;
}
}
