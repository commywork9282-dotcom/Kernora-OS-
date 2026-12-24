// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <string>

namespace kengine
{
struct Edid {
    std::string maker;
    std::string note;
    std::string model;
    std::string serial;
    uint32_t product = 0;
    uint32_t number = 0;
    uint32_t week = 0;
    uint32_t year = 0;
    uint32_t modelYear = 0;
    int millimetresWide = 0;
    int millimetresHigh = 0;

    static std::optional<Edid> read(std::span<const uint8_t> data);
    std::string identifier() const;
    std::string vendor(std::istream &pnpIds) const;
};

std::string md5(std::span<const uint8_t> data);
std::array<uint8_t, 20> sha1(std::span<const uint8_t> data);
std::string modelOf(const std::string &connector, const std::optional<Edid> &edid, const std::string &nameless);
std::string screenCode(const std::string &connector, const std::string &model, const std::optional<Edid> &edid);
}
