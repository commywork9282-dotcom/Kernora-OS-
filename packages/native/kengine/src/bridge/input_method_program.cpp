// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_method.h"
#include "bridge.h"
#include "settings.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <optional>

extern "C" {
#include <sys/pidfd.h>
}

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

InputMethod::~InputMethod()
{
    for (auto *source : {m_timer, m_configSource, m_childSource}) {
        if (source) {
            wl_event_source_remove(source);
        }
    }
    if (m_child > 0) {
        pidfd_send_signal(m_childWatch.get(), SIGKILL, nullptr, 0);
        while (waitpid(m_child, nullptr, 0) < 0 && errno == EINTR) {
        }
    }
}

void InputMethod::watchProgramConfiguration()
{
    m_timer = wl_event_loop_add_timer(m_bridge.loop(), [](void *data) {
        static_cast<InputMethod *>(data)->programDeadline();
        return 0;
    }, this);
    if (m_timer) {
        openConfigurationWatch();
        programConfigurationChanged();
        report();
    }
}

void InputMethod::openConfigurationWatch()
{
    kdp::UniqueFd watch(inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    if (!watch) {
        return;
    }
    std::map<int, std::map<std::string, bool>> names;
    for (const auto &file : kengine::Settings::places("kwinrc")) {
        const auto config = std::filesystem::path(file).lexically_normal();
        for (auto path = config; path.has_relative_path(); path = path.parent_path()) {
            const auto folder = path.parent_path();
            const int id = inotify_add_watch(watch.get(), folder.c_str(),
                IN_ONLYDIR | IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF);
            if (id >= 0) {
                names[id][path.filename().string()] |= path != config;
                break;
            }
        }
    }
    auto *source = wl_event_loop_add_fd(m_bridge.loop(), watch.get(), WL_EVENT_READABLE, [](int fd, uint32_t, void *data) {
        auto &method = *static_cast<InputMethod *>(data);
        std::array<char, 8192> events;
        const ssize_t count = read(fd, events.data(), events.size());
        for (ssize_t offset = 0; count - offset >= static_cast<ssize_t>(sizeof(inotify_event));) {
            inotify_event event;
            std::memcpy(&event, events.data() + offset, sizeof(event));
            offset += sizeof(event);
            if (event.mask & (IN_IGNORED | IN_Q_OVERFLOW | IN_MOVE_SELF | IN_DELETE_SELF)) {
                method.openConfigurationWatch();
                method.programConfigurationChanged();
                return 0;
            }
            const auto watched = method.m_configNames.find(event.wd);
            if (event.len && watched != method.m_configNames.end()) {
                const auto name = watched->second.find(events.data() + offset);
                if (name != watched->second.end()) {
                    if (name->second) {
                        method.openConfigurationWatch();
                        method.programConfigurationChanged();
                        return 0;
                    }
                    if (!(event.mask & IN_CREATE)) {
                        method.programConfigurationChanged();
                    }
                }
            }
            offset += event.len;
        }
        return 0;
    }, this);
    if (source) {
        if (m_configSource) {
            wl_event_source_remove(m_configSource);
        }
        m_configSource = source;
        m_configWatch = std::move(watch);
        m_configNames = std::move(names);
    }
}

void InputMethod::programConfigurationChanged()
{
    auto wanted = configured();
    if (wanted == m_desktop) {
        return;
    }
    m_desktop = std::move(wanted);
    m_crashes = 0;
    m_replacing = m_child > 0;
    if (m_replacing) {
        stopProgram();
    } else {
        wl_event_source_timer_update(m_timer, 0);
        restartProgram();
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
    posix_spawnattr_t attributes;
    const bool attributed = posix_spawnattr_init(&attributes) == 0;
    sigset_t signals;
    sigemptyset(&signals);
    const bool spawned = posix_spawn_file_actions_adddup2(&actions, remote.get(), socketNumber) == 0
        && attributed
        && posix_spawnattr_setsigmask(&attributes, &signals) == 0
        && posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK) == 0
        && posix_spawnp(&m_child, args.front(), &actions, &attributes, args.data(), environment.data()) == 0;
    posix_spawn_file_actions_destroy(&actions);
    if (attributed) {
        posix_spawnattr_destroy(&attributes);
    }
    if (!spawned) {
        m_child = -1;
        return false;
    }

    m_childWatch = kdp::UniqueFd(pidfd_open(m_child, 0));
    if (m_childWatch) {
        m_childSource = wl_event_loop_add_fd(m_bridge.loop(), m_childWatch.get(), WL_EVENT_READABLE, [](int, uint32_t, void *data) {
            static_cast<InputMethod *>(data)->programExited();
            return 0;
        }, this);
    }
    if (!m_childSource) {
        kill(m_child, SIGKILL);
        while (waitpid(m_child, nullptr, 0) < 0 && errno == EINTR) {
        }
        m_child = -1;
        m_childWatch = {};
        return false;
    }
    m_started = Clock::now();
    m_peer = wl_client_create(m_bridge.wayland(), server.get());
    if (!m_peer) {
        stopProgram();
        return true;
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
    m_method = nullptr;
    deactivate();
    stopProgram();
}

void InputMethod::stopProgram()
{
    if (m_child > 0 && !m_stopping) {
        m_stopping = true;
        pidfd_send_signal(m_childWatch.get(), SIGTERM, nullptr, 0);
        wl_event_source_timer_update(m_timer, 1000);
    }
    if (m_peer) {
        wl_client_destroy(m_peer);
    }
}

void InputMethod::programExited()
{
    pid_t waited;
    do {
        waited = waitpid(m_child, nullptr, WNOHANG);
    } while (waited < 0 && errno == EINTR);
    if (waited == 0 || (waited < 0 && errno != ECHILD)) {
        return;
    }
    wl_event_source_remove(std::exchange(m_childSource, nullptr));
    m_childWatch = {};
    wl_event_source_timer_update(m_timer, 0);
    m_child = -1;
    m_stopping = false;
    if (m_peer) {
        wl_client_destroy(m_peer);
    }
    if (std::exchange(m_replacing, false)) {
        restartProgram();
        return;
    }
    if (Clock::now() - m_started > 20s) {
        m_crashes = 0;
    }
    if (++m_crashes < 5) {
        wl_event_source_timer_update(m_timer, 250);
    }
}

void InputMethod::programDeadline()
{
    if (m_stopping) {
        pidfd_send_signal(m_childWatch.get(), SIGKILL, nullptr, 0);
    } else {
        restartProgram();
    }
}

void InputMethod::restartProgram()
{
    if (m_child < 0 && !m_desktop.empty() && m_crashes < 5 && !startProgram(m_desktop) && ++m_crashes < 5) {
        wl_event_source_timer_update(m_timer, 250);
    }
}
}
