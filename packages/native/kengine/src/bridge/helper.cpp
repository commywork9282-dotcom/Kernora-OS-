// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

namespace bridge
{
namespace
{
using namespace std::chrono_literals;

constexpr auto patience = 5s;
constexpr auto longLife = 10s;
constexpr auto firstPause = 250ms;
constexpr std::chrono::milliseconds longestPause = 30s;

void keep(int fd, const char *name)
{
    if (fd >= 0) {
        fcntl(fd, F_SETFD, 0);
        setenv(name, std::to_string(fd).c_str(), 1);
    } else {
        unsetenv(name);
    }
}
}

pid_t launch(char *const *program, const Environment &environment, int socket, int word)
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
    for (const auto &[name, value] : environment) {
        if (value) {
            setenv(name, value->c_str(), 1);
        } else {
            unsetenv(name);
        }
    }
    keep(socket, "KDP_SOCKET");
    keep(word, "KDP_READY");
    execvp(program[0], program);
    std::fprintf(stderr, "kdp-bridge: cannot start %s: %s\n", program[0], std::strerror(errno));
    _exit(127);
}

Helper::Helper(Bridge &bridge, std::string program, std::function<void()> settled)
    : m_bridge(bridge)
    , m_program(std::move(program))
    , m_settled(std::move(settled))
    , m_timer(wl_event_loop_add_timer(bridge.loop(), timeUp, this))
{
}

Helper::~Helper()
{
    if (m_word) {
        wl_event_source_remove(m_word);
    }
    wl_event_source_remove(m_timer);
    if (m_process > 0) {
        kill(m_process, SIGTERM);
    }
}

void Helper::wake(std::chrono::milliseconds after)
{
    wl_event_source_timer_update(m_timer, static_cast<int>(after.count()));
}

void Helper::start()
{
    int sockets[2];
    int words[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) != 0) {
        settle();
        return;
    }
    kdp::UniqueFd ours(sockets[0]);
    const kdp::UniqueFd theirs(sockets[1]);
    if (pipe2(words, O_CLOEXEC) != 0) {
        settle();
        return;
    }
    kdp::UniqueFd listening(words[0]);
    const kdp::UniqueFd speaking(words[1]);

    char *const program[] = {m_program.data(), nullptr};
    m_started = Clock::now();
    m_process = launch(program, {{"WAYLAND_DISPLAY", m_bridge.name()}, {"DISPLAY", std::nullopt}, {"XAUTHORITY", std::nullopt}},
                       theirs.get(), speaking.get());
    if (m_process < 0) {
        settle();
        return;
    }
    m_bridge.trust(m_process);
    m_bridge.introduce(std::move(ours), m_process, shellRole | captureRole);
    if (m_settled) {
        m_word = wl_event_loop_add_fd(m_bridge.loop(), listening.get(), WL_EVENT_READABLE, told, this);
        wake(patience);
    }
}

void Helper::reap()
{
    if (m_process <= 0 || waitpid(m_process, nullptr, WNOHANG) != m_process) {
        return;
    }
    m_process = -1;
    m_bridge.trust(-1);
    m_pause = Clock::now() - m_started >= longLife ? firstPause : std::clamp(m_pause * 2, std::chrono::milliseconds(firstPause), longestPause);
    std::fprintf(stderr, "kdp-bridge: %s has ended, it starts again in %lld ms\n", m_program.c_str(), static_cast<long long>(m_pause.count()));
    settle();
    wake(m_pause);
}

int Helper::told(int, uint32_t, void *data)
{
    static_cast<Helper *>(data)->settle();
    return 0;
}

int Helper::timeUp(void *data)
{
    auto *helper = static_cast<Helper *>(data);
    if (helper->m_process < 0) {
        helper->start();
    } else {
        helper->settle();
    }
    return 0;
}

void Helper::settle()
{
    if (m_word) {
        wl_event_source_remove(std::exchange(m_word, nullptr));
    }
    if (const auto settled = std::exchange(m_settled, nullptr)) {
        settled();
    }
}
}
