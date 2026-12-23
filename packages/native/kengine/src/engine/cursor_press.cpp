// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cursor_press.h"

#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

extern "C" {
#include <sys/pidfd.h>
}

namespace kengine
{
namespace
{
constexpr size_t mostBytes = 64 << 20;
constexpr Nanoseconds patience = 10000000000;
constexpr int cannotStart = 127;

template<typename Number>
std::string text(Number number)
{
    std::array<char, 32> room{};
    const auto [end, error] = std::to_chars(room.data(), room.data() + room.size(), number);
    return error == std::errc{} ? std::string(room.data(), end) : std::string();
}

[[noreturn]] void become(char **words, int output, pid_t parent)
{
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    const int nothing = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (getppid() == parent && nothing >= 0 && dup2(nothing, STDIN_FILENO) >= 0 && dup2(output, STDOUT_FILENO) >= 0) {
        execv(words[0], words);
    }
    _exit(cannotStart);
}
}

struct CursorPress::Run {
    CursorWish wish;
    std::function<void(CursorPictures)> done;
    kdp::UniqueFd output;
    kdp::UniqueFd process;
    std::vector<std::byte> bytes;
    uint64_t timer = 0;
};

CursorPress::CursorPress(Loop &loop, std::string program)
    : m_loop(loop)
    , m_program(std::move(program))
{
}

CursorPress::~CursorPress()
{
    while (!m_runs.empty()) {
        m_runs.front().done = {};
        finish(m_runs.begin(), false);
    }
}

void CursorPress::print(const CursorWish &wish, std::function<void(CursorPictures)> done)
{
    std::vector<std::string> words{m_program, text(wish.size), text(wish.scale)};
    words.insert(words.end(), wish.drawings.begin(), wish.drawings.end());
    std::vector<char *> raw;
    for (std::string &word : words) {
        raw.push_back(word.data());
    }
    raw.push_back(nullptr);
    int pipes[2];
    if (m_program.empty() || pipe2(pipes, O_CLOEXEC) < 0) {
        return;
    }
    kdp::UniqueFd ours(pipes[0]);
    const kdp::UniqueFd theirs(pipes[1]);
    const pid_t self = getpid();
    const pid_t child = fork();
    if (child == 0) {
        become(raw.data(), theirs.get(), self);
    }
    if (child < 0) {
        return;
    }
    kdp::UniqueFd process(pidfd_open(child, 0));
    fcntl(ours.get(), F_SETFL, O_NONBLOCK);
    const auto run = m_runs.insert(m_runs.end(), Run{wish, std::move(done), std::move(ours), std::move(process), {}, 0});
    run->timer = m_loop.at(monotonicNow() + patience, [this, run] {
        run->timer = 0;
        finish(run, false);
    });
    if (!m_loop.watch(run->output.get(), EPOLLIN, [this, run](uint32_t) {
            pull(run);
        })) {
        finish(run, false);
    }
}

void CursorPress::pull(std::list<Run>::iterator run)
{
    std::array<std::byte, 65536> part;
    while (true) {
        const ssize_t count = read(run->output.get(), part.data(), part.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        }
        if (count <= 0) {
            finish(run, count == 0);
            return;
        }
        if (run->bytes.size() + static_cast<size_t>(count) > mostBytes) {
            finish(run, false);
            return;
        }
        run->bytes.insert(run->bytes.end(), part.begin(), part.begin() + count);
    }
}

void CursorPress::finish(std::list<Run>::iterator run, bool whole)
{
    m_loop.forget(run->output.get());
    if (run->timer) {
        m_loop.cancel(run->timer);
    }
    if (run->process) {
        pidfd_send_signal(run->process.get(), SIGKILL, nullptr, 0);
        siginfo_t info{};
        waitid(P_PIDFD, static_cast<id_t>(run->process.get()), &info, WEXITED);
    }
    const auto done = std::move(run->done);
    std::optional<CursorPictures> pictures;
    if (whole && done) {
        pictures = readDrawnCursors(run->bytes, run->wish.drawings.size(), run->wish.scale);
    }
    m_runs.erase(run);
    if (pictures) {
        done(std::move(*pictures));
    } else if (done) {
        std::fputs("kengine: could not draw the cursors of the theme, using its pictures\n", stderr);
    }
}
}
