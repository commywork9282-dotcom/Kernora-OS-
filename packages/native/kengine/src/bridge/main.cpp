// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "door.h"
#include "helper.h"
#include "x11/server.h"

#include "../engine/settings.h"

#include <files.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
constexpr int badUse = 64;
constexpr int cannotStart = 69;
constexpr std::chrono::milliseconds farewell{300};

struct Running {
    bridge::Bridge &bridge;
    std::unique_ptr<bridge::Helper> desk;
    char **program = nullptr;
    kdp::UniqueFd announcer;
    pid_t child = -1;

    void announce()
    {
        const auto &screen = bridge.xwayland().display();
        const std::string words = "WAYLAND_DISPLAY=" + bridge.name() + "\nDISPLAY=" + screen.name() + "\nXAUTHORITY=" + screen.authority() + "\n\n";
        if (write(announcer.get(), words.data(), words.size()) != static_cast<ssize_t>(words.size())) {
            bridge.stop(cannotStart);
        }
    }
    void begin()
    {
        if (announcer) {
            announce();
        }
        if (program) {
            const auto &screen = bridge.xwayland().display();
            child = bridge::launch(program, {{"WAYLAND_DISPLAY", bridge.name()}, {"DISPLAY", screen.name()}, {"XAUTHORITY", screen.authority()}});
            if (child < 0) {
                bridge.stop(cannotStart);
            }
        }
    }
};

int stopped(int, void *data)
{
    static_cast<Running *>(data)->bridge.stop(0);
    return 0;
}

int childChanged(int, void *data)
{
    auto *running = static_cast<Running *>(data);
    int status = 0;
    if (running->desk) {
        running->desk->reap();
    }
    if (running->child > 0 && waitpid(running->child, &status, WNOHANG) == running->child) {
        running->child = -1;
        running->bridge.stop(WIFEXITED(status) ? WEXITSTATUS(status) : 1);
    }
    return 0;
}

std::chrono::milliseconds patienceOf(const kengine::Settings &kwinrc, std::chrono::milliseconds usual)
{
    constexpr double longest = 3'600'000;
    const double value = kwinrc.number("Windows", "KillPingTimeout", static_cast<double>(usual.count()));
    return value >= 0 && value <= longest ? std::chrono::milliseconds(static_cast<int64_t>(value)) : usual;
}
}

int main(int count, char **words)
{
    std::string display;
    std::string desk;
    char **program = nullptr;
    for (int i = 1; i < count; ++i) {
        const std::string_view word = words[i];
        if (word == "--" && i + 1 < count) {
            program = words + i + 1;
            break;
        }
        if (word == "--display" && i + 1 < count) {
            display = words[++i];
            continue;
        }
        if (word == "--desk" && i + 1 < count) {
            desk = words[++i];
            continue;
        }
        std::fputs("usage: kdp-bridge [--display NAME] [--desk PROGRAM] [-- PROGRAM [ARGUMENT...]]\n", stderr);
        return badUse;
    }
    std::signal(SIGPIPE, SIG_IGN);
    kdp::allowManyFiles();

    std::unique_ptr<kdp::Display> engine = kdp::Display::connect("kdp-bridge");
    if (!engine) {
        std::fputs("kdp-bridge: there is no display engine\n", stderr);
        return cannotStart;
    }
    bridge::Bridge bridge(std::move(engine));
    bridge.forbearance.limit = patienceOf(kengine::Settings::read(kengine::Settings::places("kwinrc")), bridge.forbearance.limit);
    Running running{bridge, nullptr, program, bridge::inherited("KDP_ANNOUNCE")};
    wl_event_source *signals[] = {
        wl_event_loop_add_signal(bridge.loop(), SIGTERM, stopped, &running),
        wl_event_loop_add_signal(bridge.loop(), SIGINT, stopped, &running),
        wl_event_loop_add_signal(bridge.loop(), SIGCHLD, childChanged, &running),
    };
    int code = cannotStart;
    const bool returns = std::getenv("KDP_ENGINE_RETURNS") != nullptr;
    unsetenv("KDP_ENGINE_RETURNS");
    bridge::Door door;
    if (door.take() ? bridge.start(door.name(), door.socket()) : bridge.start(display)) {
        std::printf("%s\n", bridge.name().c_str());
        std::fflush(stdout);
        if (desk.empty()) {
            running.begin();
        } else {
            running.desk = std::make_unique<bridge::Helper>(bridge, desk, [&running] {
                running.begin();
            });
            running.desk->start();
        }
        code = bridge.run();
        if (door && code == 0) {
            door.shut();
        } else if (door && !returns) {
            door.awaitShut(farewell);
        }
    }
    running.desk.reset();
    for (wl_event_source *signal : signals) {
        wl_event_source_remove(signal);
    }
    if (running.child > 0) {
        kill(running.child, SIGTERM);
    }
    return code;
}
