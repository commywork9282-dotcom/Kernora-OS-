// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "lights.h"

#include <cmath>

using namespace kengine;

namespace
{
bool near(float one, double other, double allowed)
{
    return std::abs(one - other) <= allowed;
}
}

CASE("warm light has the colours of KWin")
{
    struct Known {
        float kelvin;
        double green;
        double blue;
    };
    for (const Known &known : {Known{1000, 0.18172716, 0.0152}, {1900, 0.51943421, 0.0152}, {2000, 0.54360078, 0.08679949}, {2700, 0.67645822, 0.34786758}, {3500, 0.77987699, 0.54642268},
                               {4500, 0.86860704, 0.73688797}, {5000, 0.90198230, 0.81465502}, {5500, 0.93853986, 0.88130458}, {6000, 0.97107439, 0.94305985},
                               {6400, 0.99448139, 0.98899179}}) {
        const Gains gains = warmGains(known.kelvin);
        CHECK(gains[0] == 1);
        CHECK(near(gains[1], known.green, 0.6 / 255));
        CHECK(near(gains[2], known.blue, 0.6 / 255));
    }
    CHECK((warmGains(6500) == Gains{1, 1, 1}));
    CHECK((warmGains(9000) == Gains{1, 1, 1}));
    CHECK(warmGains(10) == warmGains(1000));
}

CASE("warm light turns white into its own colour, lets blue shine into red and never goes above it")
{
    const auto lit = [](const Tint &tint, std::array<float, 3> light) {
        std::array<float, 3> seen{};
        for (size_t i = 0; i < 3; ++i) {
            seen[i] = tint.mix[i * 3] * light[0] + tint.mix[i * 3 + 1] * light[1] + tint.mix[i * 3 + 2] * light[2];
        }
        return seen;
    };
    for (const float kelvin : {1000.0f, 2000.0f, 3500.0f, 5000.0f, 6400.0f}) {
        const Gains gains = warmGains(kelvin);
        const Tint tint = tintOf(gains);
        const auto white = lit(tint, {1, 1, 1});
        for (size_t i = 0; i < 3; ++i) {
            CHECK(near(tint.most[i], std::pow(gains[i], 2.2), 1e-5));
            CHECK(near(white[i], tint.most[i], 1e-3));
        }
        CHECK(lit(tint, {0, 1, 1})[0] > 0.001f);
    }
    const Tint half = tintOf({0.5f, 0.5f, 0.5f});
    for (size_t i = 0; i < 9; ++i) {
        CHECK(near(half.mix[i], i % 4 ? 0 : std::pow(0.5, 2.2), 1e-4));
    }
}

CASE("brightness without a backlight is a gain between five and two hundred nits")
{
    Light light;
    CHECK(light.gain() == 1);
    light.set(0.5f, true);
    CHECK(!light.advance(60000));
    CHECK(near(light.gain(), std::pow(102.5 / 200, 1 / 2.2), 1e-5));
    light.dim(0);
    while (light.advance(60000)) { }
    CHECK(near(light.gain(), std::pow(5.0 / 200, 1 / 2.2), 1e-5));
    light.set(0.5f, false);
    CHECK(light.gain() == 1);
}

CASE("brightness changes by at most three per second as the eye sees it")
{
    for (const uint32_t refresh : {60000u, 144000u}) {
        Light light;
        light.advance(refresh);
        light.set(0, true);
        int frames = 1;
        float last = 1;
        while (light.advance(refresh)) {
            const double step = std::pow(last, 1 / 2.2) - std::pow(light.level(), 1 / 2.2);
            CHECK(near(static_cast<float>(step), 3000.0 / refresh, 1e-3));
            last = light.level();
            ++frames;
        }
        CHECK(std::abs(frames - static_cast<int>(refresh) / 3000) <= 1);
        CHECK(light.level() == 0);
    }
}

CASE("a backlight does the work instead of the picture")
{
    Light light;
    light.advance(60000);
    light.setBacklight(Backlight::Jumps);
    light.set(0.2f, true);
    CHECK(!light.advance(60000));
    CHECK(light.level() == 0.2f && light.gain() == 1);
    light.setBacklight(Backlight::Glides);
    CHECK(!light.advance(60000));
    light.set(1, true);
    CHECK(light.advance(60000));
    CHECK(light.level() > 0.2f && light.level() < 1 && light.gain() == 1);
}

CASE("warmth moves evenly from where it is")
{
    Warmth warmth;
    CHECK(warmth.at(5) == 6500 && !warmth.moving(5));
    warmth.set(4500, 1000, 100);
    CHECK(warmth.at(100) == 6500 && warmth.at(600) == 5500 && warmth.at(1100) == 4500);
    CHECK(warmth.moving(1099) && !warmth.moving(1100));
    warmth.set(6500, 1000, 600);
    CHECK(warmth.at(600) == 5500 && warmth.at(1100) == 6000 && warmth.at(9000) == 6500);
    warmth.set(3000, 0, 9000);
    CHECK(warmth.at(9000) == 3000);
}

CHECK_MAIN
