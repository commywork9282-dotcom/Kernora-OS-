// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drm/drm.h"
#include "effects/taste.h"
#include "engine.h"
#include "settings.h"
#include "headless.h"
#include "loop.h"

#include <files.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <clocale>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <pwd.h>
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
const std::string displaysFile = "kwinoutputconfig.json";

struct Arguments {
    std::optional<kengine::Headless::Shape> headless;
    std::string picture;
    std::optional<float> scale;
    kdp::UniqueFd trusted;
    kdp::UniqueFd ready;
    char **program = nullptr;
};

template<typename Number>
bool parse(std::string_view text, Number &value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

kdp::UniqueFd given(std::string_view text)
{
    int fd = -1;
    const bool good = parse(text, fd) && fd > STDERR_FILENO && fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
    return kdp::UniqueFd(good ? fd : -1);
}

bool parseShape(std::string_view text, kengine::Headless::Shape &shape)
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
        } else if (word == "--trust") {
            if (!(arguments.trusted = given(value))) {
                return std::nullopt;
            }
        } else if (word == "--ready") {
            if (!(arguments.ready = given(value))) {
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

std::unique_ptr<kengine::Backend> makeBackend(const Arguments &arguments, kengine::Headless *&headless)
{
    if (arguments.headless) {
        auto made = std::make_unique<kengine::Headless>(*arguments.headless, kengine::Headless::Clock::Real);
        headless = made.get();
        return made;
    }
    return kengine::makeDrmBackend();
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
    std::fprintf(stderr, "kengine: cannot start %s: %s\n", program[0], std::strerror(errno));
    _exit(127);
}

kengine::Snapping readSnapping(const kengine::Settings &settings, const kengine::Settings &habits)
{
    const kengine::Snapping usual;
    const auto number = [&](const char *key, float otherwise, float most) {
        const double value = settings.number("Windows", key, otherwise);
        return value >= 0 && value <= most ? static_cast<float>(value) : otherwise;
    };
    const auto habit = [&](const char *key, double otherwise) {
        const double value = habits.number("KDE", key, otherwise);
        return value >= 0 && value <= 10000 ? value : otherwise;
    };
    const auto milliseconds = [&](const char *key, kengine::Nanoseconds otherwise) {
        return static_cast<kengine::Nanoseconds>(habit(key, static_cast<double>(otherwise) / 1e6) * 1e6);
    };
    return {settings.flag("Windows", "ElectricBorderTiling", usual.tiles),
            settings.flag("Windows", "ElectricBorderMaximize", usual.maximises),
            number("ElectricBorderCornerRatio", usual.corner, 1),
            number("BorderSnapZone", usual.screenZone, 1000),
            number("WindowSnapZone", usual.windowZone, 1000),
            number("CenterSnapZone", usual.middleZone, 1000),
            settings.flag("Windows", "SnapOnlyWhenOverlapping", usual.onlyOverlapping),
            settings.flag("MouseBindings", "DoubleClickBorderToMaximize", usual.fillsFromEdge),
            static_cast<float>(habit("StartDragDist", usual.pullDistance)),
            milliseconds("StartDragTime", usual.pullTime),
            milliseconds("DoubleClickInterval", usual.doubleClick)};
}

void refresh(kengine::Engine::Options &options)
{
    const kengine::CursorChoice pointer = kengine::chosenCursor();
    options.cursorTheme = pointer.theme;
    options.cursorSize = pointer.size;
    const auto windows = kengine::Settings::read(kengine::Settings::places("kwinrc"));
    options.snapping = readSnapping(windows, kengine::Settings::read(kengine::Settings::places("kdeglobals")));
    options.manners = kengine::Manners::read(windows);
    options.ornament = kengine::Ornament::read(windows);
    options.placing = kengine::placingOf(windows);
    options.rules = [] {
        return kengine::RuleBook::read(kengine::Settings::read(kengine::Settings::places("kwinrulesrc")));
    };
}

std::string besideMe(const char *program)
{
    std::error_code problem;
    const std::filesystem::path own = std::filesystem::read_symlink("/proc/self/exe", problem);
    const std::string beside = own.parent_path() / program;
    return !problem && access(beside.c_str(), X_OK) == 0 ? beside : std::string();
}

std::vector<kengine::Cover> coversOfGreeter(const std::string &runtime)
{
    const passwd *greeter = getpwnam("sddm");
    if (!greeter) {
        return {};
    }
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch());
    return kengine::takeCovers({"/var/lib/kernora/greeter-cover", runtime, greeter->pw_uid, now.count()});
}

std::string readDisplays()
{
    const std::vector<std::string> places = kengine::Settings::places(displaysFile);
    for (auto place = places.rbegin(); place != places.rend(); ++place) {
        if (std::ifstream file(*place); file) {
            constexpr std::streamsize most = 1 << 20;
            std::string text(most, '\0');
            file.read(text.data(), most);
            text.resize(static_cast<size_t>(file.gcount()));
            return text;
        }
    }
    return {};
}

void keepDisplays(const std::string &text)
{
    const std::vector<std::string> places = kengine::Settings::places(displaysFile);
    if (places.empty()) {
        return;
    }
    const std::string &place = places.back();
    std::error_code problem;
    std::filesystem::create_directories(std::filesystem::path(place).parent_path(), problem);
    const std::string fresh = place + ".new";
    kdp::UniqueFd file(open(fresh.c_str(), O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC, 0644));
    const bool kept = file && write(file.get(), text.data(), text.size()) == static_cast<ssize_t>(text.size()) && fsync(file.get()) == 0;
    if (!kept || std::rename(fresh.c_str(), place.c_str()) != 0) {
        std::fprintf(stderr, "kengine: could not keep the screen settings in %s\n", place.c_str());
        std::filesystem::remove(fresh, problem);
    }
}
}

int main(int count, char **words)
{
    std::setlocale(LC_MESSAGES, "");
    std::optional<Arguments> arguments = parseArguments(count, words);
    if (!arguments) {
        std::fputs("usage: kengine [--headless WIDTHxHEIGHT[@HERTZ]] [--picture FILE] [--scale FACTOR] [--trust FD] [--ready FD] [-- PROGRAM [ARGUMENT...]]\n", stderr);
        return badUse;
    }
    const std::string directory = from("XDG_RUNTIME_DIR");
    if (directory.empty()) {
        std::fputs("kengine: XDG_RUNTIME_DIR is not set\n", stderr);
        return cannotStart;
    }

    sigset_t signals;
    sigemptyset(&signals);
    for (const int signal : {SIGINT, SIGTERM, SIGHUP, SIGCHLD}) {
        sigaddset(&signals, signal);
    }
    sigprocmask(SIG_BLOCK, &signals, nullptr);
    std::signal(SIGPIPE, SIG_IGN);
    kdp::allowManyFiles();

    kengine::Loop loop;
    kengine::Headless *headless = nullptr;
    const std::unique_ptr<kengine::Backend> backend = makeBackend(*arguments, headless);
    if (!backend || !loop.valid()) {
        std::fputs("kengine: no way to show anything\n", stderr);
        return cannotStart;
    }

    kengine::Engine::Options options;
    options.directory = directory;
    options.scale = arguments->scale;
    options.refresh = refresh;
    refresh(options);
    options.layout = {from("XKB_DEFAULT_RULES"), from("XKB_DEFAULT_MODEL"), from("XKB_DEFAULT_LAYOUT"), from("XKB_DEFAULT_VARIANT"), from("XKB_DEFAULT_OPTIONS")};
    options.displays = readDisplays();
    options.covers = coversOfGreeter(directory);
    options.keepDisplays = keepDisplays;
    options.props = kengine::effects::taste();
    options.cursorPress = besideMe("kdp-cursors");
    options.pointerPlane = from("KENGINE_POINTER") != "drawn";
    options.direct = from("KENGINE_SCANOUT") != "drawn";
    if (const std::string drawing = from("KENGINE_DRAWING"); drawing == "whole") {
        options.drawing = kengine::Engine::Drawing::Whole;
    } else if (drawing == "checked") {
        options.drawing = kengine::Engine::Drawing::Checked;
    }
    int code = 0;
    {
        kengine::Engine engine(loop, *backend, options);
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

        if (arguments->trusted && !engine.server().adopt(std::move(arguments->trusted), sessionRoles)) {
            return cannotStart;
        }
        if (arguments->ready) {
            const std::string line = engine.server().display() + '\n';
            if (write(arguments->ready.get(), line.data(), line.size()) != static_cast<ssize_t>(line.size())) {
                return cannotStart;
            }
            arguments->ready = {};
        }

        code = loop.run();
        if (headless && !arguments->picture.empty() && !headless->save(arguments->picture)) {
            std::fputs("kengine: cannot write the picture\n", stderr);
        }
        if (child > 0) {
            kill(child, SIGTERM);
        }
        loop.forget(waiting.get());
    }
    return code;
}
