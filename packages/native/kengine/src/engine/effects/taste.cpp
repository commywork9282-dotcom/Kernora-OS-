// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "taste.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <utility>

namespace kengine::effects
{
namespace
{
constexpr std::string_view launcherScheme = "applications:";
constexpr Color usualWindow{248 / 255.0f, 249 / 255.0f, 1, 1};
constexpr std::streamsize mostRemembered = 1 << 20;

class Kept
{
public:
    explicit Kept(std::vector<std::string> files)
        : m_files(std::move(files))
    {
    }

    const Settings &now()
    {
        std::vector<Stamp> stamps;
        for (const std::string &file : m_files) {
            struct stat info {};
            stamps.push_back(::stat(file.c_str(), &info) == 0 ? Stamp{info.st_ino, info.st_size, info.st_mtim.tv_sec, info.st_mtim.tv_nsec} : Stamp{});
        }
        if (stamps != m_stamps) {
            m_stamps = std::move(stamps);
            m_settings = Settings::read(m_files);
        }
        return m_settings;
    }

private:
    struct Stamp {
        ino_t file = 0;
        off_t size = 0;
        time_t seconds = 0;
        long nanoseconds = 0;
        bool operator==(const Stamp &) const = default;
    };

    std::vector<std::string> m_files;
    std::vector<Stamp> m_stamps;
    Settings m_settings;
};

std::string framesFile()
{
    const char *state = std::getenv("XDG_STATE_HOME");
    if (state && *state == '/') {
        return std::string(state) + "/kernora/launch-frames";
    }
    const char *home = std::getenv("HOME");
    return home && *home == '/' ? std::string(home) + "/.local/state/kernora/launch-frames" : std::string();
}

std::string remembered(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }
    std::string text(static_cast<size_t>(mostRemembered), '\0');
    file.read(text.data(), mostRemembered);
    text.resize(static_cast<size_t>(file.gcount()));
    return text;
}

void remember(const std::string &path, const std::string &text)
{
    std::error_code problem;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), problem);
    const std::string fresh = path + ".new";
    std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();
    if (!file || std::rename(fresh.c_str(), path.c_str()) != 0) {
        std::filesystem::remove(fresh, problem);
    }
}
}

std::optional<Color> colourOf(std::string_view text)
{
    std::array<int, 3> parts{};
    for (size_t i = 0; i < parts.size(); ++i) {
        const size_t comma = text.find(',');
        const std::string_view part = text.substr(0, comma);
        const auto [end, problem] = std::from_chars(part.data(), part.data() + part.size(), parts[i]);
        if (problem != std::errc{} || end != part.data() + part.size() || parts[i] < 0 || parts[i] > 255 || (comma == std::string_view::npos) != (i + 1 == parts.size())) {
            return std::nullopt;
        }
        text.remove_prefix(comma == std::string_view::npos ? text.size() : comma + 1);
    }
    return Color{static_cast<float>(parts[0]) / 255, static_cast<float>(parts[1]) / 255, static_cast<float>(parts[2]) / 255, 1};
}

bool pinnedIn(const Settings &applets, const std::vector<std::string> &names)
{
    for (const std::string &group : applets.groups()) {
        const std::string_view inner = "][Applets][";
        const size_t at = group.find(inner);
        if (!group.starts_with("Containments][") || at == std::string::npos || group.find(']', at + inner.size()) != std::string::npos) {
            continue;
        }
        const std::string plugin = applets.text(group, "plugin", "");
        if (plugin != "org.kde.plasma.icontasks" && plugin != "org.kde.plasma.taskmanager") {
            continue;
        }
        for (std::string launcher : applets.list(group + "][Configuration][General", "launchers")) {
            if (launcher.starts_with(launcherScheme)) {
                launcher.erase(0, launcherScheme.size());
            } else {
                launcher.resize(std::min(launcher.find('?'), launcher.size()));
                launcher.erase(0, launcher.rfind('/') + 1);
            }
            const std::string app = plainName(launcher);
            if (std::ranges::any_of(names, [&](const std::string &name) { return sameApp(name, app); })) {
                return true;
            }
        }
    }
    return false;
}

Props taste()
{
    std::vector<std::string> files = Settings::places("kdeglobals");
    std::ranges::copy(Settings::places("kwinrc"), std::back_inserter(files));
    const auto settings = std::make_shared<Kept>(std::move(files));
    const std::vector<std::string> own = Settings::places("plasma-org.kde.plasma.desktop-appletsrc");
    const auto applets = std::make_shared<Kept>(own.empty() ? own : std::vector<std::string>{own.back()});
    Props props;
    props.speed = [settings] {
        return std::clamp(settings->now().number("KDE", "AnimationDurationFactor", 1), 0.0, 100.0);
    };
    props.colour = [settings](bool header) {
        const Settings &now = settings->now();
        const Color window = colourOf(now.text("Colors:Window", "BackgroundNormal", "")).value_or(usualWindow);
        return header ? colourOf(now.text("Colors:Header", "BackgroundNormal", "")).value_or(window) : window;
    };
    props.pinned = [applets](const std::vector<std::string> &names) {
        return pinnedIn(applets->now(), names);
    };
    props.corner = [settings] {
        return std::clamp(settings->now().number("Round-Corners", "Size", usualCorner), 0.0, 1000.0);
    };
    if (const std::string place = framesFile(); !place.empty()) {
        props.frames = remembered(place);
        props.keepFrames = [place](const std::string &text) {
            remember(place, text);
        };
    }
    return props;
}
}
