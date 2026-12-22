// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "drm/choices.h"
#include "drm/drm.h"

#include <drm_fourcc.h>
#include <linux/input-event-codes.h>

#include <array>
#include <cstring>
#include <limits>

using namespace kdengine;
using namespace kdengine::drm;

namespace
{
drmModeModeInfo mode(uint32_t clock = 148500)
{
    drmModeModeInfo result{};
    result.clock = clock;
    result.hdisplay = 1920;
    result.vdisplay = 1080;
    result.htotal = 2200;
    result.vtotal = 1125;
    return result;
}

template<typename T>
void write(std::vector<std::byte> &bytes, size_t offset, const T &value)
{
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}
}

CASE("DRM backend factory is linked without opening hardware")
{
    CHECK(makeDrmBackend() != nullptr);
}

CASE("refresh uses pixel timing and rounds to the nearest millihertz")
{
    auto info = mode(148352);
    info.vrefresh = 33;
    CHECK(refreshMillihertz(info) == 59940);
    info.flags = DRM_MODE_FLAG_INTERLACE;
    CHECK(refreshMillihertz(info) == 119880);
    info.flags |= DRM_MODE_FLAG_DBLSCAN;
    CHECK(refreshMillihertz(info) == 59940);
    info.flags = DRM_MODE_FLAG_DBLSCAN;
    CHECK(refreshMillihertz(info) == 29970);
    info.vscan = 3;
    CHECK(refreshMillihertz(info) == 9990);
    info.htotal = 0;
    CHECK(refreshMillihertz(info) == 0);
    info.htotal = info.vtotal = 1;
    info.vscan = 1;
    info.clock = UINT32_MAX;
    CHECK(refreshMillihertz(info) == UINT32_MAX);
}

CASE("mode choice keeps the preferred size and raises refresh within it")
{
    auto large = mode(500000);
    large.hdisplay = 2160;
    auto preferred = mode();
    preferred.type = DRM_MODE_TYPE_PREFERRED;
    auto invalid = mode(1000000);
    invalid.htotal = 1234;
    const std::array modes = {large, preferred, invalid, mode(297000), mode(297000)};
    CHECK(chooseMode(modes) == 3);
    CHECK(chooseMode(std::span(modes).first(1)) == 0);
    CHECK(chooseMode(std::span(modes).subspan(2, 1)) == std::nullopt);
    CHECK(chooseMode({}) == std::nullopt);
}

CASE("CRTC assignment can move existing owners to fit a constrained connector")
{
    const std::array routes = {Route{0b011, 0}, Route{0b110, 1}, Route{0b001, 0}, Route{0b1000, 3}};
    const auto result = assignCrtcs(routes, 3);
    CHECK(result[0] == 1);
    CHECK(result[1] == 2);
    CHECK(result[2] == 0);
    CHECK(!result[3]);
    const auto existing = assignCrtcs(std::span(routes).first(2), 3);
    CHECK(existing[0] == 0);
    CHECK(existing[1] == 1);
    const std::array edge = {Route{0x80000000u, 999}, Route{0x80000000u, 31}};
    CHECK(assignCrtcs(edge, 0)[1] == std::nullopt);
    CHECK(assignCrtcs(edge, 100)[1] == 31);
    CHECK(assignCrtcs(edge, 100)[0] == std::nullopt);
}

CASE("connectors compete for the same primary plane across different CRTCs")
{
    const std::array routes = {Route{0b011, 0}, Route{0b100, 2}};
    const std::array<uint32_t, 2> planes = {0b101, 0b010};
    const auto assigned = assignScanout(routes, 3, planes);
    CHECK(assigned[0] && assigned[0]->crtc == 1 && assigned[0]->plane == 1);
    CHECK(assigned[1] && assigned[1]->crtc == 2 && assigned[1]->plane == 0);
    CHECK(!assignScanout(routes, 3, {})[0]);
}

CASE("IN_FORMATS reads unaligned windows and filters by fourcc")
{
    drm_format_modifier_blob header{FORMAT_BLOB_CURRENT, 0, 66, 25, 4, 289};
    std::vector<std::byte> bytes(header.modifiers_offset + header.count_modifiers * sizeof(drm_format_modifier));
    write(bytes, 0, header);
    write(bytes, 25, uint32_t{DRM_FORMAT_ARGB8888});
    write(bytes, 25 + 65 * 4, uint32_t{DRM_FORMAT_XRGB8888});
    write(bytes, 289, drm_format_modifier{2, 64, 0, 42});
    write(bytes, 313, drm_format_modifier{1, 0, 0, 99});
    write(bytes, 337, drm_format_modifier{2, 64, 0, DRM_FORMAT_MOD_LINEAR});
    write(bytes, 361, drm_format_modifier{2, 64, 0, 42});
    auto parsed = parseModifiers(bytes, DRM_FORMAT_XRGB8888);
    CHECK((parsed == std::vector<uint64_t>{DRM_FORMAT_MOD_LINEAR, 42}));
    CHECK(parseModifiers(bytes, DRM_FORMAT_ARGB8888) == std::vector<uint64_t>{99});
    CHECK(parseModifiers(bytes, DRM_FORMAT_RGB565) == std::vector<uint64_t>{});
    CHECK(!parseModifiers(std::span(bytes).first(bytes.size() - 1), DRM_FORMAT_XRGB8888));
    write(bytes, 361, drm_format_modifier{4, 64, 0, 42});
    CHECK(!parseModifiers(bytes, DRM_FORMAT_XRGB8888));
    write(bytes, 361, drm_format_modifier{1, UINT32_MAX, 0, 42});
    CHECK(!parseModifiers(bytes, DRM_FORMAT_XRGB8888));
}

CASE("IN_FORMATS rejects hostile ranges and unsupported headers")
{
    std::vector<std::byte> bytes(80);
    const auto rejects = [&](drm_format_modifier_blob header) {
        write(bytes, 0, header);
        CHECK(!parseModifiers(bytes, DRM_FORMAT_XRGB8888));
    };
    CHECK(!parseModifiers(std::span(bytes).first(23), DRM_FORMAT_XRGB8888));
    rejects({FORMAT_BLOB_CURRENT, 0, UINT32_MAX, 24, 1, 28});
    rejects({FORMAT_BLOB_CURRENT, 0, 1, UINT32_MAX, 1, 28});
    rejects({FORMAT_BLOB_CURRENT, 0, 1, 24, UINT32_MAX, 28});
    rejects({FORMAT_BLOB_CURRENT, 0, 2, 24, 1, 28});
    rejects({FORMAT_BLOB_CURRENT, 0, 1, 8, 1, 28});
    rejects({FORMAT_BLOB_CURRENT + 1, 0, 1, 24, 1, 28});
    rejects({FORMAT_BLOB_CURRENT, 1, 1, 24, 1, 28});
}

CASE("wheel steps preserve signed high resolution and finger scroll has no steps")
{
    CHECK(wheelSteps(15, AxisSource::Wheel) == 15);
    CHECK(wheelSteps(-30, AxisSource::Wheel) == -30);
    CHECK(wheelSteps(120, AxisSource::Wheel) == 120);
    CHECK(wheelSteps(-240, AxisSource::Wheel) == -240);
    CHECK(wheelSteps(-0.7, AxisSource::Wheel) == -1);
    CHECK(wheelSteps(120, AxisSource::Finger) == 0);
    CHECK(wheelSteps(-120, AxisSource::Continuous) == 0);
    CHECK(wheelSteps(std::numeric_limits<double>::infinity(), AxisSource::Wheel) == 0);
    CHECK(wheelSteps(std::numeric_limits<double>::quiet_NaN(), AxisSource::Wheel) == 0);
    CHECK(wheelSteps(1e20, AxisSource::Wheel) == INT32_MAX);
    CHECK(wheelSteps(-1e20, AxisSource::Wheel) == INT32_MIN);
}

CASE("only Ctrl Alt F1 through F12 switch and Shift reserves the rescue chord")
{
    const std::array keys = {KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8,
                             KEY_F9, KEY_F10, KEY_F11, KEY_F12};
    for (size_t i = 0; i < keys.size(); ++i) {
        CHECK(consoleNumber(keys[i], true, true, false) == i + 1);
        CHECK(consoleNumber(keys[i], true, true, true) == 0);
        CHECK(consoleNumber(keys[i], true, false, false) == 0);
        CHECK(consoleNumber(keys[i], false, true, false) == 0);
    }
    CHECK(consoleNumber(KEY_F13, true, true, false) == 0);
    CHECK(consoleNumber(KEY_ESC, true, true, false) == 0);
}

CHECK_MAIN
