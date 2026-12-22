/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "demo.h"

#include <charconv>
#include <cstdio>
#include <string_view>

namespace {

constexpr int bad_use = 64;
constexpr uint32_t longest = 86400;

}

int main(int count, char **words)
{
    std::optional<demo::Clock::time_point> end;
    if (count > 1) {
        const std::string_view text = count == 3 && std::string_view(words[1]) == "--seconds" ? words[2] : "";
        uint32_t seconds = 0;
        const auto [rest, wrong] = std::from_chars(text.data(), text.data() + text.size(), seconds);
        if (text.empty() || wrong != std::errc{} || rest != text.data() + text.size() || seconds > longest) {
            std::fputs("usage: kdp-demo [--seconds N]\n", stderr);
            return bad_use;
        }
        end = demo::Clock::now() + std::chrono::seconds(seconds);
    }
    const auto display = kdp::Display::connect("kdp-demo");
    if (!display) {
        std::fputs("kdp-demo: there is no display engine\n", stderr);
        return 1;
    }
    demo::Demo demo(*display);
    if (!demo.start()) {
        std::fputs("kdp-demo: the display engine does not answer\n", stderr);
        return 1;
    }
    return demo.run(end);
}
