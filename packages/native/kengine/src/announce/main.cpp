// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <systemd/sd-bus.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/signalfd.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{
constexpr int cannotStart = 69;
constexpr const char *place = "org.kde.KWinWrapper";
constexpr std::array<std::string_view, 3> names{"WAYLAND_DISPLAY", "DISPLAY", "XAUTHORITY"};
constexpr size_t longest = 16384;
using Variables = std::vector<std::pair<std::string, std::string>>;
using Message = std::unique_ptr<sd_bus_message, decltype(&sd_bus_message_unref)>;

bool say(sd_bus *bus, sd_bus_message *message, const char *what)
{
    sd_bus_error error = SD_BUS_ERROR_NULL;
    const int result = sd_bus_call(bus, message, 0, &error, nullptr);
    if (result < 0) {
        std::fprintf(stderr, "kdp-announce: %s: %s\n", what, error.message ? error.message : std::strerror(-result));
    }
    sd_bus_error_free(&error);
    return result >= 0;
}

bool tellBus(sd_bus *bus, const Variables &variables)
{
    sd_bus_message *made = nullptr;
    int result = sd_bus_message_new_method_call(bus, &made, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "UpdateActivationEnvironment");
    const Message message(made, sd_bus_message_unref);
    if (result >= 0) {
        result = sd_bus_message_open_container(made, 'a', "{ss}");
    }
    for (const auto &[name, value] : variables) {
        if (result >= 0) {
            result = sd_bus_message_append(made, "{ss}", name.c_str(), value.c_str());
        }
    }
    return result >= 0 && sd_bus_message_close_container(made) >= 0 && say(bus, made, "the environment of the message bus");
}

bool tellServices(sd_bus *bus, const Variables &variables)
{
    sd_bus_message *made = nullptr;
    int result = sd_bus_message_new_method_call(bus, &made, "org.freedesktop.systemd1", "/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager", "SetEnvironment");
    const Message message(made, sd_bus_message_unref);
    if (result >= 0) {
        result = sd_bus_message_open_container(made, 'a', "s");
    }
    for (const auto &[name, value] : variables) {
        if (result >= 0) {
            result = sd_bus_message_append(made, "s", (name + '=' + value).c_str());
        }
    }
    return result >= 0 && sd_bus_message_close_container(made) >= 0 && say(bus, made, "the environment of the services");
}

Variables understood(std::string_view words)
{
    Variables variables;
    if (const char *engine = std::getenv("KDP_DISPLAY"); engine && *engine) {
        variables.emplace_back("KDP_DISPLAY", engine);
    }
    while (!words.empty()) {
        const std::string_view line = words.substr(0, words.find('\n'));
        words.remove_prefix(std::min(words.size(), line.size() + 1));
        const size_t middle = line.find('=');
        if (middle != line.npos && middle + 1 < line.size() && std::ranges::find(names, line.substr(0, middle)) != names.end()) {
            variables.emplace_back(line.substr(0, middle), line.substr(middle + 1));
        }
    }
    return variables;
}

int announce(sd_bus *bus, const Variables &variables, bool first)
{
    if (!tellBus(bus, variables)) {
        return first ? cannotStart : 0;
    }
    tellServices(bus, variables);
    const int result = first ? sd_bus_request_name(bus, place, 0) : 0;
    if (result < 0) {
        std::fprintf(stderr, "kdp-announce: the name %s: %s\n", place, std::strerror(-result));
        return cannotStart;
    }
    return 0;
}
}

int main()
{
    sigset_t signals;
    sigemptyset(&signals);
    for (const int signal : {SIGINT, SIGTERM, SIGHUP}) {
        sigaddset(&signals, signal);
    }
    sigprocmask(SIG_BLOCK, &signals, nullptr);
    const int stop = signalfd(-1, &signals, SFD_CLOEXEC | SFD_NONBLOCK);

    sd_bus *opened = nullptr;
    int result = stop < 0 ? -errno : sd_bus_open_user(&opened);
    const std::unique_ptr<sd_bus, decltype(&sd_bus_flush_close_unref)> bus(opened, sd_bus_flush_close_unref);
    if (result < 0) {
        std::fprintf(stderr, "kdp-announce: no message bus: %s\n", std::strerror(-result));
        return cannotStart;
    }
    std::string words;
    bool announced = false;
    std::array<pollfd, 3> waits{pollfd{sd_bus_get_fd(opened), POLLIN, 0}, pollfd{stop, POLLIN, 0}, pollfd{STDIN_FILENO, POLLIN, 0}};
    while (true) {
        while ((result = sd_bus_process(opened, nullptr)) > 0) { }
        if (result < 0) {
            return 1;
        }
        if (poll(waits.data(), waits.size(), -1) < 0 && errno != EINTR) {
            return 1;
        }
        if (waits[1].revents) {
            return 0;
        }
        if (waits[2].revents) {
            std::array<char, 4096> read;
            const ssize_t size = ::read(STDIN_FILENO, read.data(), read.size());
            if (size == 0) {
                return 0;
            }
            if (size < 0 && errno != EINTR) {
                return 1;
            }
            words.append(read.data(), static_cast<size_t>(std::max<ssize_t>(size, 0)));
            for (size_t end; (end = words.find("\n\n")) != words.npos; words.erase(0, end + 2)) {
                if (const int code = announce(opened, understood(std::string_view(words).substr(0, end)), !announced)) {
                    return code;
                }
                announced = true;
            }
            if (words.size() > longest) {
                return 1;
            }
        }
    }
}
