// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace kdengine
{
struct Mode {
    int width = 0;
    int height = 0;
    uint32_t refresh = 60000;
    bool preferred = false;
};

struct Monitor {
    std::string connector;
    std::string maker;
    std::string model;
    std::string identifier;
    std::string hash;
    std::string path;
    int millimetresWide = 0;
    int millimetresHigh = 0;
    bool internal = false;
};

struct Spot {
    int x = 0;
    int y = 0;
    int priority = 0;
    bool enabled = true;
};

class Displays
{
public:
    static Displays parse(std::string_view text);
    static std::optional<size_t> bestMode(std::span<const Mode> modes);
    static float bestScale(const Monitor &monitor, const Mode &mode, bool laptop);

    std::optional<size_t> mode(const Monitor &monitor, std::span<const Mode> modes) const;
    float scale(const Monitor &monitor, const Mode &mode, bool laptop) const;
    std::optional<std::vector<Spot>> spots(std::span<const Monitor> monitors, bool closed) const;

private:
    struct Known {
        std::string identifier;
        std::string hash;
        std::string path;
        std::string connector;
        std::optional<Mode> mode;
        std::optional<float> scale;
    };
    struct Member {
        size_t known = 0;
        Spot spot;
    };
    struct Setup {
        std::vector<Member> members;
        bool closed = false;
    };

    std::optional<size_t> find(const Monitor &monitor) const;

    std::vector<Known> m_known;
    std::vector<Setup> m_setups;
};
}
