// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace kengine
{
class Settings
{
public:
    struct Entry {
        std::string value;
        bool fixed = false;
    };
    using Group = std::unordered_map<std::string, Entry>;
    using Groups = std::unordered_map<std::string, Group>;

    static Settings read(const std::vector<std::string> &files);
    static std::vector<std::string> places(const std::string &name);
    std::optional<std::string> text(std::string_view group, std::string_view key) const;
    std::string text(std::string_view group, std::string_view key, std::string_view otherwise) const;
    bool flag(std::string_view group, std::string_view key, bool otherwise) const;
    double number(std::string_view group, std::string_view key, double otherwise) const;
    std::vector<std::string> groups() const;
    std::vector<std::string_view> keys(std::string_view group) const;
    std::vector<std::string> list(std::string_view group, std::string_view key) const;

private:
    Groups m_groups;
};
}
