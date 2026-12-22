// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <string>

namespace kdengine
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
}
