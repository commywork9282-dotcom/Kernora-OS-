// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ornament.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <span>
#include <unistd.h>

namespace kengine
{
namespace
{
constexpr const char *group = "Round-Corners";
constexpr float tolerance = 1;
constexpr float widestGap = 40;
constexpr int longestRow = 5;
constexpr std::array<std::string_view, 9> neverDressed = {"kwin",    "kwin_x11",   "kwin_wayland",             "kdp-desk", "kscreenlocker_greet", "ksmserver",
                                                          "krunner", "ksplashqml", "ksmserver-logout-greeter"};
constexpr std::string_view dash = " \u2014 ";

char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool contains(std::string_view text, std::string_view part)
{
    return !std::ranges::search(text, part, {}, lower, lower).empty() || part.empty();
}

float number(const Settings &settings, const char *key, double otherwise, double most)
{
    const double value = settings.number(group, key, otherwise);
    return static_cast<float>(value >= 0 && value <= most ? value : otherwise);
}

Color color(const Settings &settings, const char *key, Color otherwise, const char *alpha, double usual)
{
    const std::vector<std::string> parts = settings.list(group, key);
    std::array<int, 3> read{};
    const bool good = parts.size() >= read.size() && std::ranges::equal(read, std::span(parts).first(read.size()), [](int &value, const std::string &part) {
        const auto [end, wrong] = std::from_chars(part.data(), part.data() + part.size(), value);
        return wrong == std::errc() && end == part.data() + part.size() && value >= 0 && value <= 255;
    });
    if (good) {
        otherwise = {static_cast<float>(read[0]) / 255, static_cast<float>(read[1]) / 255, static_cast<float>(read[2]) / 255, 0};
    }
    otherwise.alpha = number(settings, alpha, usual, 255) / 255;
    return otherwise;
}

struct Row {
    std::vector<std::pair<float, float>> spans;
    float end;
    std::vector<bool> &found;

    bool reaches(float start, float gap, int count) const
    {
        if (std::abs(start - end) <= tolerance) {
            return count >= 2;
        }
        if (start > end || count > longestRow) {
            return false;
        }
        bool any = false;
        for (size_t i = 0; i < spans.size(); ++i) {
            const auto [at, length] = spans[i];
            const float space = count ? gap : at - start;
            const float from = count ? start : at;
            if (space > widestGap || std::abs(at - from) > tolerance || length <= 0 || !reaches(from + length + space, space, count + 1)) {
                continue;
            }
            found[i] = true;
            any = true;
        }
        return any;
    }
};
}

Ornament Ornament::read(const Settings &settings)
{
    Ornament result;
    result.on = settings.flag("Plugins", "kwin4_effect_shapecornersEnabled", true);
    Look &rest = result.looks.resting;
    Look &lit = result.looks.lit;
    constexpr Color white{1, 1, 1, 0};
    constexpr Color black{0, 0, 0, 0};
    lit.corner = number(settings, "Size", 12, 1000);
    rest.corner = number(settings, "InactiveCornerRadius", 12, 1000);
    lit.line = number(settings, "OutlineThickness", 1, 100);
    rest.line = number(settings, "InactiveOutlineThickness", 1, 100);
    lit.lineColor = color(settings, "OutlineColor", white, "ActiveOutlineAlpha", 40);
    rest.lineColor = color(settings, "InactiveOutlineColor", white, "InactiveOutlineAlpha", 28);
    lit.reach = number(settings, "ShadowSize", 60, 1000);
    rest.reach = number(settings, "InactiveShadowSize", 40, 1000);
    lit.shade = color(settings, "ShadowColor", black, "ActiveShadowAlpha", 128);
    rest.shade = color(settings, "InactiveShadowColor", black, "InactiveShadowAlpha", 64);
    result.blend = static_cast<Nanoseconds>(number(settings, "AnimationDuration", 250, 10000)) * 1000000;
    result.excluded = settings.list(group, "Exclusions");
    return result;
}

bool Ornament::suits(std::string_view program, std::string_view app, std::string_view title) const
{
    if (std::ranges::find(neverDressed, program) != neverDressed.end()) {
        return false;
    }
    const std::string name = std::string(program) + ' ' + std::string(app);
    if (const size_t at = title.find(dash); at != std::string_view::npos) {
        title.remove_prefix(at + dash.size());
    }
    return std::ranges::none_of(excluded, [&](const std::string &part) {
        return contains(name, part) || contains(title, part);
    });
}

std::vector<bool> inRows(const std::vector<Rect> &windows, const Rect &room)
{
    std::vector<bool> found(windows.size());
    std::vector<std::pair<float, float>> across;
    std::vector<std::pair<float, float>> along;
    for (const Rect &window : windows) {
        across.emplace_back(window.x, window.width);
        along.emplace_back(window.y, window.height);
    }
    Row{std::move(across), room.right(), found}.reaches(room.x, 0, 0);
    Row{std::move(along), room.bottom(), found}.reaches(room.y, 0, 0);
    return found;
}

bool fills(const Rect &window, const Rect &room)
{
    return std::abs(window.x - room.x) <= tolerance && std::abs(window.y - room.y) <= tolerance && std::abs(window.width - room.width) <= tolerance
        && std::abs(window.height - room.height) <= tolerance;
}

std::string programOf(uint32_t process)
{
    char path[4096];
    const ssize_t length = readlink(("/proc/" + std::to_string(process) + "/exe").c_str(), path, sizeof path);
    const std::string_view whole(path, length > 0 ? static_cast<size_t>(length) : 0);
    return std::string(whole.substr(whole.rfind('/') + 1));
}
}
