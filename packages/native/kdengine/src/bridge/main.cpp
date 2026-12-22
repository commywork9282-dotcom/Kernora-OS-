// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "x11/server.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
constexpr int badUse = 64;
constexpr int cannotStart = 69;

struct Running {
    bridge::Bridge &bridge;
    pid_t child = -1;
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
    if (running->child > 0 && waitpid(running->child, &status, WNOHANG) == running->child) {
        running->child = -1;
        running->bridge.stop(WIFEXITED(status) ? WEXITSTATUS(status) : 1);
    }
    return 0;
}

pid_t launch(char **program, const bridge::Bridge &bridge)
{
    const pid_t child = fork();
    if (child != 0) {
        return child;
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    std::signal(SIGPIPE, SIG_DFL);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    setenv("WAYLAND_DISPLAY", bridge.name().c_str(), 1);
    setenv("DISPLAY", bridge.xwayland().display().name().c_str(), 1);
    setenv("XAUTHORITY", bridge.xwayland().display().authority().c_str(), 1);
    unsetenv("KDP_SOCKET");
    execvp(program[0], program);
    std::fprintf(stderr, "kdp-bridge: cannot start %s: %s\n", program[0], std::strerror(errno));
    _exit(127);
}
}

int main(int count, char **words)
{
    std::string display;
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
        std::fputs("usage: kdp-bridge [--display NAME] [-- PROGRAM [ARGUMENT...]]\n", stderr);
        return badUse;
    }
    std::signal(SIGPIPE, SIG_IGN);

    std::unique_ptr<kdp::Display> engine = kdp::Display::connect("kdp-bridge");
    if (!engine) {
        std::fputs("kdp-bridge: there is no display engine\n", stderr);
        return cannotStart;
    }
    bridge::Bridge bridge(std::move(engine));
    Running running{bridge};
    wl_event_source *signals[] = {
        wl_event_loop_add_signal(bridge.loop(), SIGTERM, stopped, &running),
        wl_event_loop_add_signal(bridge.loop(), SIGINT, stopped, &running),
        wl_event_loop_add_signal(bridge.loop(), SIGCHLD, childChanged, &running),
    };
    int code = cannotStart;
    if (bridge.start(display)) {
        std::printf("%s\n", bridge.name().c_str());
        std::fflush(stdout);
        if (program) {
            running.child = launch(program, bridge);
        }
        if (!program || running.child > 0) {
            code = bridge.run();
        }
    }
    for (wl_event_source *signal : signals) {
        wl_event_source_remove(signal);
    }
    if (running.child > 0) {
        kill(running.child, SIGTERM);
    }
    return code;
}
