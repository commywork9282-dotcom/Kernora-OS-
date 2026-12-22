// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drm/drm.h"
#include "engine.h"
#include "settings.h"
#include "headless.h"
#include "loop.h"

#include <algorithm>
#include <charconv>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <sys/epoll.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{
constexpr int badUse = 64;
constexpr int cannotStart = 69;
constexpr uint32_t sessionRoles = 1 | 2 | 4 | 8;

struct Arguments {
    std::optional<kdengine::Headless::Shape> headless;
    std::string picture;
    std::optional<float> scale;
    char **program = nullptr;
};

template<typename Number>
bool parse(std::string_view text, Number &value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

bool parseShape(std::string_view text, kdengine::Headless::Shape &shape)
{
    const size_t cross = text.find('x');
    if (cross == std::string_view::npos) {
        return false;
    }
    const size_t at = std::min(text.find('@', cross), text.size());
    uint32_t hertz = 60;
    if (!parse(text.substr(0, cross), shape.width) || !parse(text.substr(cross + 1, at - cross - 1), shape.height)
        || (at < text.size() && !parse(text.substr(at + 1), hertz))) {
        return false;
    }
    shape.refresh = hertz * 1000;
    return shape.width > 0 && shape.height > 0 && shape.width <= 16384 && shape.height <= 16384 && hertz > 0 && hertz <= 1000;
}

std::optional<Arguments> parseArguments(int count, char **words)
{
    Arguments arguments;
    for (int i = 1; i < count; ++i) {
        const std::string_view word = words[i];
        if (word == "--") {
            arguments.program = i + 1 < count ? words + i + 1 : nullptr;
            return arguments;
        }
        if (i + 1 == count) {
            return std::nullopt;
        }
        const std::string_view value = words[++i];
        if (word == "--headless") {
            if (!parseShape(value, arguments.headless.emplace())) {
                return std::nullopt;
            }
        } else if (word == "--picture") {
            arguments.picture = value;
        } else if (word == "--scale") {
            if (!parse(value, arguments.scale.emplace()) || !(*arguments.scale >= 0.5f && *arguments.scale <= 8)) {
                return std::nullopt;
            }
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

std::string from(const char *name)
{
    const char *value = std::getenv(name);
    return value ? value : "";
}

std::unique_ptr<kdengine::Backend> makeBackend(const Arguments &arguments, kdengine::Headless *&headless)
{
    if (arguments.headless) {
        auto made = std::make_unique<kdengine::Headless>(*arguments.headless, kdengine::Headless::Clock::Real);
        headless = made.get();
        return made;
    }
    return kdengine::makeDrmBackend();
}

pid_t launch(char **program, const std::string &display, int socket)
{
    const pid_t child = fork();
    if (child != 0) {
        return child;
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    setenv("KDP_DISPLAY", display.c_str(), 1);
    const int kept = dup(socket);
    setenv("KDP_SOCKET", std::to_string(kept).c_str(), 1);
    execvp(program[0], program);
    std::fprintf(stderr, "kdengine: cannot start %s: %s\n", program[0], std::strerror(errno));
    _exit(127);
}

kdengine::Snapping readSnapping(const kdengine::Settings &settings)
{
    const kdengine::Snapping usual;
    const auto number = [&](const char *key, float otherwise, float most) {
        const double value = settings.number("Windows", key, otherwise);
        return value >= 0 && value <= most ? static_cast<float>(value) : otherwise;
    };
    return {settings.flag("Windows", "ElectricBorderTiling", usual.tiles),
            settings.flag("Windows", "ElectricBorderMaximize", usual.maximises),
            number("ElectricBorderCornerRatio", usual.corner, 1),
            number("BorderSnapZone", usual.screenZone, 1000),
            number("WindowSnapZone", usual.windowZone, 1000)};
}

kdengine::Displays readDisplays()
{
    const std::vector<std::string> places = kdengine::Settings::places("kwinoutputconfig.json");
    for (auto place = places.rbegin(); place != places.rend(); ++place) {
        if (std::ifstream file(*place); file) {
            constexpr std::streamsize most = 1 << 20;
            std::string text(most, '\0');
            file.read(text.data(), most);
            return kdengine::Displays::parse(std::string_view(text).substr(0, static_cast<size_t>(file.gcount())));
        }
    }
    return {};
}
}

int main(int count, char **words)
{
    const std::optional<Arguments> arguments = parseArguments(count, words);
    if (!arguments) {
        std::fputs("usage: kdengine [--headless WIDTHxHEIGHT[@HERTZ]] [--picture FILE] [--scale FACTOR] [-- PROGRAM [ARGUMENT...]]\n", stderr);
        return badUse;
    }
    const std::string directory = from("XDG_RUNTIME_DIR");
    if (directory.empty()) {
        std::fputs("kdengine: XDG_RUNTIME_DIR is not set\n", stderr);
        return cannotStart;
    }

    sigset_t signals;
    sigemptyset(&signals);
    for (const int signal : {SIGINT, SIGTERM, SIGHUP, SIGCHLD}) {
        sigaddset(&signals, signal);
    }
    sigprocmask(SIG_BLOCK, &signals, nullptr);
    std::signal(SIGPIPE, SIG_IGN);

    kdengine::Loop loop;
    kdengine::Headless *headless = nullptr;
    const std::unique_ptr<kdengine::Backend> backend = makeBackend(*arguments, headless);
    if (!backend || !loop.valid()) {
        std::fputs("kdengine: no way to show anything\n", stderr);
        return cannotStart;
    }

    kdengine::Engine::Options options;
    options.directory = directory;
    options.scale = arguments->scale;
    const auto pointer = kdengine::Settings::read(kdengine::Settings::places("kcminputrc"));
    const std::string theme = from("XCURSOR_THEME");
    options.cursorTheme = pointer.text("Mouse", "cursorTheme", theme.empty() ? "breeze_cursors" : theme);
    if (uint32_t size = 0; (parse(from("XCURSOR_SIZE"), size) || pointer.text("Mouse", "cursorSize")) && size <= 1024) {
        size = static_cast<uint32_t>(std::clamp(pointer.number("Mouse", "cursorSize", size ? size : 24), 1.0, 1024.0));
        options.cursorSize = size;
    }
    options.layout = {from("XKB_DEFAULT_RULES"), from("XKB_DEFAULT_MODEL"), from("XKB_DEFAULT_LAYOUT"), from("XKB_DEFAULT_VARIANT"), from("XKB_DEFAULT_OPTIONS")};
    options.displays = readDisplays();
    const auto windows = kdengine::Settings::read(kdengine::Settings::places("kwinrc"));
    options.snapping = readSnapping(windows);
    options.ornament = kdengine::Ornament::read(windows);
    int code = 0;
    {
        kdengine::Engine engine(loop, *backend, options);
        if (!engine.start()) {
            return cannotStart;
        }

        pid_t child = -1;
        const kdp::UniqueFd waiting(signalfd(-1, &signals, SFD_CLOEXEC | SFD_NONBLOCK));
        loop.watch(waiting.get(), EPOLLIN, [&](uint32_t) {
            signalfd_siginfo signal{};
            while (read(waiting.get(), &signal, sizeof(signal)) == sizeof(signal)) {
                if (signal.ssi_signo != SIGCHLD) {
                    loop.stop(0);
                    continue;
                }
                int status = 0;
                while (const pid_t ended = waitpid(-1, &status, WNOHANG)) {
                    if (ended < 0) {
                        break;
                    }
                    if (ended == child) {
                        child = -1;
                        loop.stop(WIFEXITED(status) ? WEXITSTATUS(status) : 1);
                    }
                }
            }
        });

        if (arguments->program) {
            int pair[2];
            if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) < 0) {
                return cannotStart;
            }
            kdp::UniqueFd ours(pair[0]);
            const kdp::UniqueFd theirs(pair[1]);
            child = launch(arguments->program, engine.server().display(), theirs.get());
            if (child < 0 || !engine.server().adopt(std::move(ours), sessionRoles)) {
                return cannotStart;
            }
        }

        code = loop.run();
        if (headless && !arguments->picture.empty() && !headless->save(arguments->picture)) {
            std::fputs("kdengine: cannot write the picture\n", stderr);
        }
        if (child > 0) {
            kill(child, SIGTERM);
        }
        loop.forget(waiting.get());
    }
    return code;
}
