// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "door.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <memory>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr int unavailable = 69;
constexpr int mostCrashes = 3;
constexpr auto calm = 60s;
volatile sig_atomic_t stopping = 0;

void stop(int)
{
    stopping = 1;
}

int endOf(pid_t process, std::chrono::milliseconds patience)
{
    const auto end = Clock::now() + patience;
    int status = 0;
    while (true) {
        const pid_t ended = waitpid(process, &status, WNOHANG);
        if (ended == process) {
            return status;
        }
        if (ended < 0 && errno != EINTR) {
            return 0;
        }
        if (Clock::now() >= end) {
            kill(process, SIGKILL);
        }
        std::this_thread::sleep_for(5ms);
    }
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

struct Engine {
    ~Engine()
    {
        end();
    }
    bool start(char *program)
    {
        int pair[2];
        int ends[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) != 0) {
            return false;
        }
        kdp::UniqueFd ours(pair[0]);
        kdp::UniqueFd theirs(pair[1]);
        if (pipe2(ends, O_CLOEXEC) != 0) {
            return false;
        }
        const kdp::UniqueFd reading(ends[0]);
        kdp::UniqueFd writing(ends[1]);
        const std::string trusted = std::to_string(theirs.get());
        const std::string ready = std::to_string(writing.get());
        const pid_t parent = getpid();
        started = Clock::now();
        process = fork();
        if (!process) {
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            if (getppid() == parent && fcntl(theirs.get(), F_SETFD, 0) == 0 && fcntl(writing.get(), F_SETFD, 0) == 0) {
                execlp(program, program, "--trust", trusted.c_str(), "--ready", ready.c_str(), static_cast<char *>(nullptr));
            }
            _exit(unavailable);
        }
        theirs = {};
        writing = {};
        if (process < 0) {
            return false;
        }
        std::string name;
        std::array<char, 64> read;
        while (!name.ends_with('\n') && !stopping) {
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(started + patience - Clock::now());
            pollfd watch{reading.get(), POLLIN, 0};
            const int told = left > 0ms ? poll(&watch, 1, static_cast<int>(left.count())) : 0;
            if (!told) {
                std::fputs("kdp-supervise: the display engine does not get ready\n", stderr);
                break;
            }
            const ssize_t size = told > 0 ? ::read(reading.get(), read.data(), read.size()) : -1;
            if (!size || (size < 0 && errno != EINTR)) {
                break;
            }
            name.append(read.data(), static_cast<size_t>(std::max<ssize_t>(size, 0)));
        }
        if (name.size() < 2 || name.back() != '\n') {
            return false;
        }
        name.pop_back();
        setenv("KDP_DISPLAY", name.c_str(), 1);
        display = kdp::Display::use(std::move(ours), "kdp-supervise");
        return display && display->roundtrip(5s);
    }
    int end()
    {
        display.reset();
        if (process <= 0) {
            return 0;
        }
        const pid_t old = std::exchange(process, -1);
        kill(old, SIGTERM);
        return endOf(old, 5s);
    }

    std::chrono::seconds patience = 30s;
    std::unique_ptr<kdp::Display> display;
    pid_t process = -1;
    Clock::time_point started;
};

pid_t start(kdp::Display &engine, const bridge::Door &door, const kdp::UniqueFd &words, bool returns, char **program)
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
        if (returns) {
            setenv("KDP_ENGINE_RETURNS", "1", 1);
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

enum class End {
    Done,
    Failed,
    EngineGone,
};

struct Keeper {
    End serve(kdp::Display &engine)
    {
        int failures = 0;
        while (!stopping) {
            const pid_t child = start(engine, door, announcer.words, returns, program);
            if (child < 0) {
                return stopping ? End::Done : returns ? End::EngineGone : End::Failed;
            }
            const auto started = Clock::now();
            int status = 0;
            pid_t ended = 0;
            while ((ended = waitpid(child, &status, WNOHANG)) == 0 || (ended < 0 && errno == EINTR)) {
                const bool alive = engineAlive(engine, 100);
                if (stopping || announcer.ended()) {
                    door.shut();
                    kill(child, SIGTERM);
                    return stopping ? End::Done : End::Failed;
                }
                if (!alive) {
                    if (returns) {
                        endOf(child, 1s);
                    } else {
                        door.shut();
                        kill(child, SIGTERM);
                    }
                    return End::EngineGone;
                }
            }
            if (ended == child && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                return End::Done;
            }
            if (Clock::now() - started > 10s) {
                failures = 0;
            }
            const int pause = 250 << std::min(failures, 4);
            if (failures < 4) {
                ++failures;
            }
            if (!engineAlive(engine, pause)) {
                return stopping ? End::Done : End::EngineGone;
            }
        }
        return End::Done;
    }

    bridge::Door door;
    Announcer announcer;
    char **program = nullptr;
    bool returns = false;
};

void leaveMark()
{
    if (const char *directory = std::getenv("XDG_RUNTIME_DIR"); directory && *directory == '/') {
        const kdp::UniqueFd mark(open((std::string(directory) + "/kdp-failed").c_str(), O_CREAT | O_CLOEXEC | O_WRONLY | O_NOFOLLOW | O_NONBLOCK, 0600));
        constexpr std::string_view word = "failed\n";
        if (mark && write(mark.get(), word.data(), word.size()) < 0) {
            std::perror("kdp-supervise: kdp-failed");
        }
    }
}

int runEngine(Keeper &keeper, char *program, char *announcer, std::chrono::seconds patience)
{
    int crashes = 0;
    while (true) {
        Engine engine;
        engine.patience = patience;
        End end = End::EngineGone;
        if (engine.start(program)) {
            if (announcer && keeper.announcer.process < 0 && !keeper.announcer.start(announcer)) {
                return unavailable;
            }
            end = keeper.serve(*engine.display);
        } else if (!crashes && !stopping) {
            end = End::Failed;
        }
        if (stopping || end == End::Done) {
            keeper.door.shut();
            return 0;
        }
        const bool calmBefore = Clock::now() - engine.started > calm;
        const int status = engine.end();
        if (end == End::EngineGone && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            keeper.door.shut();
            return 0;
        }
        crashes = calmBefore ? 1 : crashes + 1;
        if (end == End::Failed || crashes > mostCrashes) {
            std::fputs("kdp-supervise: the display engine cannot stay, giving up\n", stderr);
            leaveMark();
            return unavailable;
        }
        std::fputs("kdp-supervise: the display engine has gone, it starts again\n", stderr);
        std::this_thread::sleep_for(100ms * crashes);
    }
}
}

int main(int argc, char **argv)
{
    char *engine = nullptr;
    char *announcer = nullptr;
    std::chrono::seconds patience = 30s;
    for (; argc > 2; argc -= 2, argv += 2) {
        if (std::string_view(argv[1]) == "--announce") {
            announcer = argv[2];
        } else if (std::string_view(argv[1]) == "--engine") {
            engine = argv[2];
        } else if (std::string_view(argv[1]) == "--patience") {
            patience = std::chrono::seconds(std::clamp(std::atoi(argv[2]), 1, 3600));
        } else {
            break;
        }
    }
    if (argc < 2) {
        return unavailable;
    }
    struct sigaction action{};
    action.sa_handler = stop;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    std::signal(SIGPIPE, SIG_IGN);

    Keeper keeper;
    keeper.program = argv + 1;
    keeper.returns = engine != nullptr;
    std::unique_ptr<kdp::Display> given;
    if (!engine) {
        given = kdp::Display::connect("kdp-supervise");
        if (!given || !given->roundtrip(5s)) {
            return unavailable;
        }
    }
    if (!keeper.door.open()) {
        std::fputs("kdp-supervise: no place for the Wayland socket\n", stderr);
        return unavailable;
    }
    if (engine) {
        return runEngine(keeper, engine, announcer, patience);
    }
    if (announcer && !keeper.announcer.start(announcer)) {
        return unavailable;
    }
    return keeper.serve(*given) == End::Done ? 0 : unavailable;
}
