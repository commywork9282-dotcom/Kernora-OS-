// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend.h"

#include <xf86drmMode.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace kengine::drm
{
uint32_t refreshMillihertz(const drmModeModeInfo &mode);
Nanoseconds blanking(const drmModeModeInfo &mode);
bool usable(const drmModeModeInfo &mode);

struct Route {
    uint32_t possible;
    std::optional<unsigned> preferred;
};

struct Pipeline {
    unsigned crtc;
    size_t plane;
};

struct CardChoice {
    bool draws = false;
    int internal = 0;
    int screens = 0;
};

std::vector<size_t> bestCards(std::span<const CardChoice> cards);
std::vector<std::optional<Pipeline>> assignScanout(std::span<const Route> routes, unsigned count,
                                                  std::span<const uint32_t> planeMasks);
std::vector<std::optional<unsigned>> assignCrtcs(std::span<const Route> routes, unsigned count);
bool isBuiltIn(uint32_t connectorType);
Turn standingTurn(std::string_view orientation);
std::optional<std::vector<uint64_t>> parseModifiers(std::span<const std::byte> blob, uint32_t format);
class Beat
{
public:
    Nanoseconds shown(Nanoseconds flipped, uint32_t millihertz);

private:
    std::optional<Nanoseconds> m_last;
    int m_early = 0;
};

int32_t wheelSteps(double v120, AxisSource source);
unsigned consoleNumber(uint32_t key, bool ctrl, bool alt, bool shift);
}
