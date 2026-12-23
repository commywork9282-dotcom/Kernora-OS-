// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <vector>

namespace bridge
{
class Programs
{
public:
    explicit Programs(std::vector<std::filesystem::path> folders = systemFolders());
    static std::vector<std::filesystem::path> systemFolders();

    static std::optional<std::filesystem::path> running(pid_t process);
    bool mayUse(const std::filesystem::path &program, std::string_view interface);
    bool applicationMayUse(const std::string &application, std::string_view interface);
    std::string iconOf(const std::string &application);
    std::string ofClass(std::string_view windowClass);
    bool announcesLaunch(const std::string &application) const;

private:
    struct Entry {
        std::string icon;
        std::string program;
        std::string windowClass;
        bool announces = true;
        std::set<std::string, std::less<>> interfaces;
    };
    void refresh();
    static std::optional<std::filesystem::path> ownFolder();
    static std::optional<Entry> read(const std::filesystem::path &file);
    static std::string canonical(std::string_view program);

    std::vector<std::filesystem::path> m_folders;
    std::vector<std::filesystem::file_time_type> m_seen;
    std::map<std::string, Entry> m_entries;
    std::map<std::string, std::set<std::string, std::less<>>> m_allowed;
};
}
