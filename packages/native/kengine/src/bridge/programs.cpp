// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "programs.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <unistd.h>
#include <utility>

namespace bridge
{
namespace
{
namespace fs = std::filesystem;
constexpr std::string_view suffix = ".desktop";
constexpr size_t mostEntries = 20000;
constexpr size_t mostLines = 20000;

std::vector<std::string_view> split(std::string_view text, char separator)
{
    std::vector<std::string_view> parts;
    while (true) {
        const size_t at = text.find(separator);
        if (const std::string_view part = text.substr(0, at); !part.empty()) {
            parts.push_back(part);
        }
        if (at == std::string_view::npos) {
            return parts;
        }
        text.remove_prefix(at + 1);
    }
}

std::string_view firstWord(std::string_view command)
{
    if (command.starts_with('"')) {
        command.remove_prefix(1);
        return command.substr(0, command.find('"'));
    }
    return command.substr(0, command.find(' '));
}

std::string_view variable(const char *name, std::string_view otherwise)
{
    const char *value = std::getenv(name);
    return value && *value ? std::string_view(value) : otherwise;
}

std::string lower(std::string_view text)
{
    std::string small(text);
    std::ranges::transform(small, small.begin(), [](char letter) {
        return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + ('a' - 'A')) : letter;
    });
    return small;
}
}

std::vector<fs::path> Programs::systemFolders()
{
    std::vector<fs::path> folders;
    for (const std::string_view folder : split(variable("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) {
        if (folder.starts_with('/')) {
            folders.push_back(fs::path(folder) / "applications");
        }
    }
    return folders;
}

Programs::Programs(std::vector<fs::path> folders)
    : m_folders(std::move(folders))
{
}

std::optional<fs::path> Programs::running(pid_t process)
{
    std::error_code problem;
    const fs::path own = "/proc/" + std::to_string(process);
    if (process <= 0 || fs::exists(own / "root/.flatpak-info", problem)) {
        return std::nullopt;
    }
    fs::path program = fs::read_symlink(own / "exe", problem);
    if (problem || program.empty()) {
        return std::nullopt;
    }
    return program;
}

bool Programs::mayUse(const fs::path &program, std::string_view interface)
{
    refresh();
    const auto at = m_allowed.find(program.string());
    return at != m_allowed.end() && at->second.contains(interface);
}

bool Programs::applicationMayUse(const std::string &application, std::string_view interface)
{
    refresh();
    const auto at = m_entries.find(application);
    return at != m_entries.end() && at->second.interfaces.contains(interface);
}

std::string Programs::iconOf(const std::string &application)
{
    refresh();
    for (const std::string &name : {application, lower(application)}) {
        if (const auto at = m_entries.find(name); at != m_entries.end() && !at->second.icon.empty()) {
            return at->second.icon;
        }
    }
    return {};
}

std::optional<fs::path> Programs::ownFolder()
{
    if (const std::string_view own = variable("XDG_DATA_HOME", {}); own.starts_with('/')) {
        return fs::path(own) / "applications";
    }
    if (const std::string_view home = variable("HOME", {}); home.starts_with('/')) {
        return fs::path(home) / ".local/share/applications";
    }
    return std::nullopt;
}

std::string Programs::ofClass(std::string_view windowClass)
{
    const std::string wanted = lower(windowClass);
    if (wanted.empty()) {
        return {};
    }
    std::error_code problem;
    const std::optional<fs::path> own = ownFolder();
    size_t count = 0;
    for (fs::directory_iterator file(own.value_or(fs::path()), problem); !problem && file != fs::directory_iterator() && count < mostEntries; file.increment(problem), ++count) {
        const std::string name = file->path().filename().string();
        if (std::error_code odd; !name.ends_with(suffix) || !fs::is_regular_file(file->path(), odd)) {
            continue;
        }
        if (const std::optional<Entry> entry = read(file->path()); entry && entry->windowClass == wanted) {
            return name.substr(0, name.size() - suffix.size());
        }
    }
    refresh();
    const auto at = std::ranges::find_if(m_entries, [&](const auto &entry) { return entry.second.windowClass == wanted; });
    return at == m_entries.end() ? std::string{} : at->first;
}

bool Programs::announcesLaunch(const std::string &application) const
{
    if (application.empty() || application.find('/') != std::string::npos) {
        return false;
    }
    std::vector<fs::path> folders = m_folders;
    if (const std::optional<fs::path> own = ownFolder()) {
        folders.insert(folders.begin(), *own);
    }
    for (const fs::path &folder : folders) {
        const fs::path file = folder / (application + std::string(suffix));
        if (std::error_code problem; !fs::is_regular_file(file, problem)) {
            continue;
        }
        const std::optional<Entry> entry = read(file);
        return entry && entry->announces;
    }
    return false;
}

void Programs::refresh()
{
    std::vector<fs::file_time_type> times;
    for (const fs::path &folder : m_folders) {
        std::error_code problem;
        const fs::file_time_type time = fs::last_write_time(folder, problem);
        times.push_back(problem ? fs::file_time_type::min() : time);
    }
    if (times == m_seen) {
        return;
    }
    m_seen = std::move(times);
    m_entries.clear();
    m_allowed.clear();
    for (const fs::path &folder : m_folders) {
        std::error_code problem;
        for (fs::directory_iterator file(folder, problem); !problem && file != fs::directory_iterator() && m_entries.size() < mostEntries; file.increment(problem)) {
            const std::string name = file->path().filename().string();
            if (!name.ends_with(suffix)) {
                continue;
            }
            const std::string id = name.substr(0, name.size() - suffix.size());
            if (m_entries.contains(id)) {
                continue;
            }
            if (std::optional<Entry> entry = read(file->path())) {
                if (!entry->interfaces.empty()) {
                    m_allowed[canonical(entry->program)].merge(std::set(entry->interfaces));
                }
                m_entries.emplace(id, std::move(*entry));
            }
        }
    }
}

std::optional<Programs::Entry> Programs::read(const fs::path &file)
{
    std::ifstream stream(file);
    std::string line;
    Entry entry;
    bool inside = false;
    bool own = false;
    for (size_t count = 0; count < mostLines && std::getline(stream, line); ++count) {
        if (line.starts_with('[')) {
            inside = line.starts_with("[Desktop Entry]");
            continue;
        }
        const size_t equals = line.find('=');
        if (!inside || equals == std::string::npos) {
            continue;
        }
        const std::string_view key = std::string_view(line).substr(0, equals);
        const std::string_view value = std::string_view(line).substr(equals + 1);
        if (key == "Icon") {
            entry.icon = value;
        } else if (key == "Exec") {
            entry.program = firstWord(value);
        } else if (key == "StartupWMClass") {
            entry.windowClass = lower(value);
        } else if (key == "X-KDE-StartupNotify" || (key == "StartupNotify" && !own)) {
            entry.announces = value != "false";
            own = own || key == "X-KDE-StartupNotify";
        } else if (key == "X-KDE-Wayland-Interfaces") {
            for (const std::string_view name : split(value, ',')) {
                entry.interfaces.emplace(name);
            }
        }
    }
    return stream.eof() ? std::optional(std::move(entry)) : std::nullopt;
}

std::string Programs::canonical(std::string_view program)
{
    std::error_code problem;
    if (program.starts_with('/')) {
        const fs::path real = fs::canonical(program, problem);
        return problem ? std::string{} : real.string();
    }
    for (const std::string_view folder : split(variable("PATH", "/usr/bin:/bin"), ':')) {
        const fs::path real = fs::canonical(fs::path(folder) / program, problem);
        if (!problem && access(real.c_str(), X_OK) == 0) {
            return real.string();
        }
    }
    return {};
}
}
