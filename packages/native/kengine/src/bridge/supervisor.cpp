// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "door.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
using namespace std::chrono_literals;
constexpr int unavailable = 69;
volatile sig_atomic_t stopping = 0;

void stop(int)
{
    stopping = 1;
}

struct Announcer {
    ~Announcer()
    {
        if (process > 0) {
            kill(process, SIGTERM);
        }
    }
    bool start(char *program)
    {
        int ends[2];
        if (pipe2(ends, O_CLOEXEC) != 0) {
            return false;
        }
        const kdp::UniqueFd reading(ends[0]);
        words = kdp::UniqueFd(ends[1]);
        const pid_t parent = getpid();
        process = fork();
        if (!process) {
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            if (getppid() == parent && dup2(reading.get(), STDIN_FILENO) == STDIN_FILENO) {
                execlp(program, program, static_cast<char *>(nullptr));
            }
            _exit(unavailable);
        }
        return process > 0;
    }
    bool ended()
    {
        if (process > 0 && waitpid(process, nullptr, WNOHANG) == process) {
            process = -1;
            return true;
        }
        return false;
    }

    kdp::UniqueFd words;
    pid_t process = -1;
};

pid_t start(kdp::Display &engine, const bridge::Door &door, const kdp::UniqueFd &words, char **program)
{
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) != 0) {
        return -1;
    }
    kdp::UniqueFd ours(pair[0]);
    kdp::UniqueFd theirs(pair[1]);
    const std::string inherited = std::to_string(theirs.get());
    const pid_t parent = getpid();
    const pid_t child = fork();
    if (!child) {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != parent || fcntl(theirs.get(), F_SETFD, 0) < 0 || !door.offer()) {
            _exit(unavailable);
        }
        setenv("KDP_SOCKET", inherited.c_str(), 1);
        if (words) {
            fcntl(words.get(), F_SETFD, 0);
            setenv("KDP_ANNOUNCE", std::to_string(words.get()).c_str(), 1);
        }
        execv(program[0], program);
        _exit(unavailable);
    }
    if (child > 0) {
        kdp::connection::open_connection(engine.channel(), 1, std::move(ours), 1 | 2 | 4 | 8, static_cast<uint32_t>(child));
        if (!engine.roundtrip(5s)) {
            kill(child, SIGTERM);
            return -1;
        }
    }
    return child;
}

bool engineAlive(kdp::Display &engine, int milliseconds)
{
    pollfd watch{engine.fd(), engine.prepare(), 0};
    const int ready = poll(&watch, 1, milliseconds);
    if (ready <= 0) {
        return !stopping;
    }
    if (watch.revents & (POLLERR | POLLNVAL | POLLHUP)) {
        return false;
    }
    return (!(watch.revents & POLLIN) || engine.dispatch()) && (!(watch.revents & POLLOUT) || engine.flush());
}
}

int main(int argc, char **argv)
{
    char *program = nullptr;
    if (argc > 2 && std::string_view(argv[1]) == "--announce") {
        program = argv[2];
        argc -= 2;
        argv += 2;
    }
    if (argc < 2) {
        return unavailable;
    }
    std::signal(SIGTERM, stop);
    std::signal(SIGINT, stop);
    auto engine = kdp::Display::connect("kdp-supervise");
    if (!engine || !engine->roundtrip(5s)) {
        return unavailable;
    }
    bridge::Door door;
    if (!door.open()) {
        std::fputs("kdp-supervise: no place for the Wayland socket\n", stderr);
        return unavailable;
    }
    Announcer announcer;
    if (program && !announcer.start(program)) {
        return unavailable;
    }
    int failures = 0;
    while (!stopping) {
        const pid_t child = start(*engine, door, announcer.words, argv + 1);
        if (child < 0) {
            return unavailable;
        }
        const auto started = std::chrono::steady_clock::now();
        int status = 0;
        pid_t ended = 0;
        while ((ended = waitpid(child, &status, WNOHANG)) == 0 || (ended < 0 && errno == EINTR)) {
            if (!engineAlive(*engine, 100) || stopping || announcer.ended()) {
                door.shut();
                kill(child, SIGTERM);
                return stopping ? 0 : unavailable;
            }
        }
        if (ended == child && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            return 0;
        }
        if (std::chrono::steady_clock::now() - started > 10s) {
            failures = 0;
        }
        const int pause = 250 << std::min(failures, 4);
        if (failures < 4) {
            ++failures;
        }
        if (!engineAlive(*engine, pause)) {
            return stopping ? 0 : unavailable;
        }
    }
    return 0;
}
