// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_method.h"
#include "bridge.h"
#include "settings.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>

extern char **environ;

namespace bridge
{
namespace
{
using namespace std::chrono_literals;
constexpr int socketNumber = 3;
constexpr uintmax_t mostConfigBytes = 1024 * 1024;

std::string_view trim(std::string_view line)
{
    const auto first = line.find_first_not_of(" \t\r");
    return first == std::string_view::npos ? std::string_view{} : line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
}

std::optional<std::string> entry(const std::string &path, std::string_view group, std::string_view key)
{
    kdp::UniqueFd fd(open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK));
    struct stat status{};
    if (!fd || fstat(fd.get(), &status) != 0 || !S_ISREG(status.st_mode) || static_cast<uintmax_t>(status.st_size) > mostConfigBytes) {
        return std::nullopt;
    }
    std::string content;
    std::array<char, 4096> chunk{};
    for (;;) {
        const ssize_t count = read(fd.get(), chunk.data(), chunk.size());
        if (count == 0) {
            break;
        }
        if (count < 0 || content.size() + count > mostConfigBytes) {
            return std::nullopt;
        }
        content.append(chunk.data(), count);
    }
    std::string_view remaining = content;
    std::optional<std::string> result;
    bool inside = false;
    while (!remaining.empty()) {
        const auto newline = remaining.find('\n');
        auto text = trim(remaining.substr(0, newline));
        remaining.remove_prefix(newline == std::string_view::npos ? remaining.size() : newline + 1);
        if (text.starts_with('[')) {
            inside = text.size() >= 2 && text.ends_with(']') && text.substr(1, text.size() - 2) == group;
        } else if (const auto equal = text.find('='); inside && equal != std::string_view::npos && trim(text.substr(0, equal)) == key) {
            result = trim(text.substr(equal + 1));
        }
    }
    return result;
}

std::string configured()
{
    std::string desktop;
    bool enabled = true;
    for (const auto &path : kengine::Settings::places("kwinrc")) {
        if (const auto value = entry(path, "Wayland", "InputMethod")) {
            desktop = *value;
        }
        if (const auto value = entry(path, "Wayland", "VirtualKeyboardEnabled")) {
            enabled = *value != "false" && *value != "0";
        }
    }
    return enabled ? desktop : std::string{};
}

std::vector<std::string> executable(const std::string &desktop)
{
    if (desktop.empty() || desktop[0] != '/' || desktop.find('\0') != std::string::npos || !desktop.ends_with(".desktop")) {
        return {};
    }
    const auto command = entry(desktop, "Desktop Entry", "Exec");
    if (!command || command->size() > 4096) {
        return {};
    }
    std::vector<std::string> words;
    std::string word;
    bool quoted = false;
    bool escaped = false;
    bool started = false;
    const auto append = [&] {
        if (started) {
            words.push_back(std::move(word));
            word.clear();
            started = false;
        }
    };
    for (size_t i = 0; i < command->size(); ++i) {
        const char c = (*command)[i];
        if (escaped) {
            word += c;
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
            started = true;
        } else if (c == '"') {
            quoted = !quoted;
            started = true;
        } else if (!quoted && (c == ' ' || c == '\t')) {
            append();
        } else if (c == '%' && i + 1 < command->size()) {
            const char field = (*command)[++i];
            if (field == '%') {
                word += '%';
                started = true;
            } else if (field == 'k') {
                word += desktop;
                started = true;
            } else if (std::string_view("fFuUic").find(field) == std::string_view::npos) {
                return {};
            }
        } else if (c == '\0') {
            return {};
        } else {
            word += c;
            started = true;
        }
    }
    if (quoted || escaped) {
        return {};
    }
    append();
    return words;
}
}

bool InputMethod::startProgram(const std::string &desktop)
{
    auto words = executable(desktop);
    if (words.empty() || words.front().empty()) {
        return false;
    }
    int socket[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, socket) != 0) {
        return false;
    }
    kdp::UniqueFd server(socket[0]), remote(socket[1]);
    std::vector<char *> args;
    for (auto &word : words) {
        args.push_back(word.data());
    }
    args.push_back(nullptr);

    std::vector<char *> environment;
    std::string socketEnvironment = "WAYLAND_SOCKET=" + std::to_string(socketNumber);
    for (auto **value = environ; *value; ++value) {
        if (!std::string_view(*value).starts_with("WAYLAND_SOCKET=")) {
            environment.push_back(*value);
        }
    }
    environment.push_back(socketEnvironment.data());
    environment.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) {
        return false;
    }
    const bool spawned = posix_spawn_file_actions_adddup2(&actions, remote.get(), socketNumber) == 0
        && posix_spawnp(&m_child, args.front(), &actions, nullptr, args.data(), environment.data()) == 0;
    posix_spawn_file_actions_destroy(&actions);
    if (!spawned) {
        m_child = -1;
        return false;
    }

    m_started = Clock::now();
    m_peer = wl_client_create(m_bridge.wayland(), server.get());
    if (!m_peer) {
        stopProgram();
        return false;
    }
    server.release();
    m_watcher.gone.notify = [](wl_listener *listener, void *) {
        Peer *watcher = wl_container_of(listener, watcher, gone);
        watcher->owner->peerGone();
    };
    wl_client_add_destroy_listener(m_peer, &m_watcher.gone);
    return true;
}

void InputMethod::peerGone()
{
    m_peer = nullptr;
    deactivate();
    m_method = nullptr;
    if (m_child > 0 && m_stopDeadline == Clock::time_point{}) {
        kill(m_child, SIGTERM);
        m_stopDeadline = Clock::now() + 1s;
    }
}

void InputMethod::stopProgram()
{
    if (m_peer) {
        wl_client_destroy(m_peer);
    }
    if (m_child > 0 && m_stopDeadline == Clock::time_point{}) {
        kill(m_child, SIGTERM);
        m_stopDeadline = Clock::now() + 1s;
    }
}

void InputMethod::programTick()
{
    const auto now = Clock::now();
    const auto wanted = configured();
    if (wanted != m_desktop) {
        m_desktop = wanted;
        m_crashes = 0;
        m_tryAgain = {};
        m_replacing = m_child > 0;
        stopProgram();
    }
    if (m_child > 0) {
        const pid_t waited = waitpid(m_child, nullptr, WNOHANG);
        if (waited == m_child || (waited < 0 && errno == ECHILD)) {
            m_child = -1;
            m_stopDeadline = {};
            if (m_peer) {
                wl_client_destroy(m_peer);
            }
            if (m_started != Clock::time_point{} && now - m_started > 20s) {
                m_crashes = 0;
            }
            if (!std::exchange(m_replacing, false)) {
                ++m_crashes;
                m_tryAgain = now + 250ms;
            }
        } else if (m_stopDeadline != Clock::time_point{} && now >= m_stopDeadline) {
            kill(m_child, SIGKILL);
        }
    }
    if (m_child < 0 && !m_desktop.empty() && m_crashes < 5 && now >= m_tryAgain && !startProgram(m_desktop)) {
        ++m_crashes;
        m_tryAgain = now + 250ms;
    }
    report();
}
}
