// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_set>
#include <utility>

namespace kengine
{
namespace
{
constexpr size_t maxFileSize = 4 * 1024 * 1024;

std::string_view trim(std::string_view value)
{
    auto isSpace = [](char c) {
        return std::isspace(static_cast<unsigned char>(c)) != 0;
    };
    while (!value.empty() && isSpace(value.front())) {
        value.remove_prefix(1);
    }
    while (!value.empty() && isSpace(value.back())) {
        value.remove_suffix(1);
    }
    return value;
}

int hexDigit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::string unescape(std::string_view value)
{
    std::string result;
    result.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 == value.size()) {
            result.push_back(value[i]);
            continue;
        }
        const char next = value[i + 1];
        switch (next) {
        case 's':
            result.push_back(' ');
            ++i;
            break;
        case 't':
            result.push_back('\t');
            ++i;
            break;
        case 'n':
            result.push_back('\n');
            ++i;
            break;
        case 'r':
            result.push_back('\r');
            ++i;
            break;
        case '\\':
            result.push_back('\\');
            ++i;
            break;
        case 'x': {
            if (i + 3 < value.size()) {
                const int high = hexDigit(value[i + 2]);
                const int low = hexDigit(value[i + 3]);
                if (high >= 0 && low >= 0) {
                    result.push_back(static_cast<char>((high << 4) | low));
                    i += 3;
                    break;
                }
            }
            result.push_back(value[i]);
            break;
        }
        default:
            result.push_back(value[i]);
            break;
        }
    }
    return result;
}

std::optional<std::string> readFile(const std::string &path)
{
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        return std::nullopt;
    }
    struct stat info{};
    if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode) || info.st_size < 0 || static_cast<uint64_t>(info.st_size) > maxFileSize) {
        close(fd);
        return std::nullopt;
    }
    std::string content;
    content.resize(static_cast<size_t>(info.st_size));
    size_t done = 0;
    while (done < content.size()) {
        const ssize_t got = read(fd, content.data() + done, content.size() - done);
        if (got <= 0) {
            close(fd);
            return std::nullopt;
        }
        done += static_cast<size_t>(got);
    }
    close(fd);
    return content;
}

std::string expand(const std::string &value)
{
    std::string result;
    size_t at = 0;
    while (at < value.size()) {
        if (value[at] != '$' || at + 1 == value.size()) {
            result.push_back(value[at++]);
            continue;
        }
        if (value[at + 1] == '$') {
            result.push_back('$');
            at += 2;
            continue;
        }
        const bool braces = value[at + 1] == '{';
        const size_t begin = at + (braces ? 2 : 1);
        size_t end = begin;
        while (end < value.size() && (std::isalnum(static_cast<unsigned char>(value[end])) || value[end] == '_')) {
            ++end;
        }
        if (end == begin || (braces && (end == value.size() || value[end] != '}'))) {
            result.push_back(value[at++]);
            continue;
        }
        if (const char *found = std::getenv(value.substr(begin, end - begin).c_str())) {
            result += found;
        }
        at = end + (braces ? 1 : 0);
    }
    return result;
}

struct Fixed {
    bool all = false;
    std::unordered_set<std::string> groups;
};

struct Reader {
    Settings::Groups &groups;
    const Fixed &before;
    Fixed &after;
    std::string group;
    bool inside = false;

    void line(std::string_view raw)
    {
        raw = trim(raw);
        if (raw.empty() || raw.front() == '#') {
            return;
        }
        if (raw.front() == '[') {
            head(raw);
            return;
        }
        const size_t equals = raw.find('=');
        std::string_view key = trim(raw.substr(0, equals));
        std::string_view flags;
        if (key.ends_with(']')) {
            const size_t open = key.rfind('[');
            if (open == std::string_view::npos || key[open + 1] != '$') {
                return;
            }
            flags = key.substr(open + 2, key.size() - open - 3);
            key = trim(key.substr(0, open));
        }
        const bool deleted = flags.find('d') != std::string_view::npos;
        if (key.empty() || (equals == std::string_view::npos && !deleted)) {
            return;
        }
        if (before.all || before.groups.contains(group)) {
            return;
        }
        Settings::Group &entries = groups[group];
        const auto at = entries.find(std::string(key));
        if (at != entries.end() && at->second.fixed) {
            return;
        }
        if (deleted) {
            entries.erase(std::string(key));
            return;
        }
        std::string value = unescape(trim(raw.substr(equals + 1)));
        if (flags.find('e') != std::string_view::npos) {
            value = expand(value);
        }
        entries.insert_or_assign(std::string(key),
                                 Settings::Entry{std::move(value), flags.find('i') != std::string_view::npos});
    }

    void head(std::string_view raw)
    {
        if (raw == "[$i]" && !inside) {
            after.all = true;
            return;
        }
        const bool fixed = raw.ends_with("][$i]");
        if (fixed) {
            raw.remove_suffix(4);
        }
        if (raw.size() < 2 || !raw.ends_with(']')) {
            return;
        }
        inside = true;
        group.assign(raw.substr(1, raw.size() - 2));
        if (fixed) {
            after.groups.insert(group);
        }
    }
};

bool parseFlag(std::string_view value, bool &result)
{
    std::string lower;
    lower.reserve(value.size());
    for (const char c : value) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "true" || lower == "on" || lower == "yes" || lower == "1") {
        result = true;
        return true;
    }
    if (lower == "false" || lower == "off" || lower == "no" || lower == "0") {
        result = false;
        return true;
    }
    return false;
}

bool parseNumber(std::string_view value, double &result)
{
    if (value.empty()) {
        return false;
    }
    double parsed = 0;
    const char *begin = value.data();
    const char *end = value.data() + value.size();
    const auto outcome = std::from_chars(begin, end, parsed, std::chars_format::general);
    if (outcome.ec != std::errc{} || outcome.ptr != end) {
        return false;
    }
    result = parsed;
    return true;
}
}

Settings Settings::read(const std::vector<std::string> &files)
{
    Settings settings;
    Fixed fixed;
    for (const std::string &path : files) {
        const std::optional<std::string> content = readFile(path);
        if (!content) {
            continue;
        }
        Fixed after = fixed;
        Reader reader{settings.m_groups, fixed, after, {}, false};
        std::string_view rest = *content;
        while (!rest.empty()) {
            const size_t end = rest.find('\n');
            std::string_view line = end == std::string_view::npos ? rest : rest.substr(0, end);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            reader.line(line);
            rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
        }
        fixed = std::move(after);
    }
    return settings;
}

std::vector<std::string> Settings::places(const std::string &name)
{
    std::vector<std::string> result;
    auto addEntry = [&](const std::string &entry) {
        if (!entry.empty() && entry.front() == '/') {
            result.push_back(entry + "/" + name);
        }
    };
    const char *dirs = std::getenv("XDG_CONFIG_DIRS");
    std::string configDirs = dirs && *dirs ? dirs : "/etc/xdg";
    std::vector<std::string> split;
    size_t start = 0;
    while (start <= configDirs.size()) {
        const size_t colon = configDirs.find(':', start);
        const std::string part = configDirs.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
        split.push_back(part);
        if (colon == std::string::npos) {
            break;
        }
        start = colon + 1;
    }
    for (auto it = split.rbegin(); it != split.rend(); ++it) {
        addEntry(*it);
    }
    const char *home = std::getenv("XDG_CONFIG_HOME");
    if (home && *home) {
        addEntry(home);
    } else {
        const char *userHome = std::getenv("HOME");
        if (userHome && *userHome) {
            addEntry(std::string(userHome) + "/.config");
        }
    }
    return result;
}

std::optional<std::string> Settings::text(std::string_view group, std::string_view key) const
{
    const auto atGroup = m_groups.find(std::string(group));
    if (atGroup == m_groups.end()) {
        return std::nullopt;
    }
    const auto atKey = atGroup->second.find(std::string(key));
    if (atKey == atGroup->second.end()) {
        return std::nullopt;
    }
    return atKey->second.value;
}

std::string Settings::text(std::string_view group, std::string_view key, std::string_view otherwise) const
{
    const std::optional<std::string> value = text(group, key);
    return value ? *value : std::string(otherwise);
}

bool Settings::flag(std::string_view group, std::string_view key, bool otherwise) const
{
    const std::optional<std::string> value = text(group, key);
    if (!value) {
        return otherwise;
    }
    bool result = otherwise;
    return parseFlag(*value, result) ? result : otherwise;
}

double Settings::number(std::string_view group, std::string_view key, double otherwise) const
{
    const std::optional<std::string> value = text(group, key);
    if (!value) {
        return otherwise;
    }
    double result = otherwise;
    return parseNumber(*value, result) ? result : otherwise;
}

std::vector<std::string> Settings::groups() const
{
    std::vector<std::string> names;
    names.reserve(m_groups.size());
    for (const auto &[name, entries] : m_groups) {
        names.push_back(name);
    }
    std::ranges::sort(names);
    return names;
}

std::vector<std::string_view> Settings::keys(std::string_view group) const
{
    std::vector<std::string_view> keys;
    if (const auto at = m_groups.find(std::string(group)); at != m_groups.end()) {
        keys.reserve(at->second.size());
        for (const auto &[key, entry] : at->second) {
            keys.push_back(key);
        }
        std::ranges::sort(keys);
    }
    return keys;
}

std::vector<std::string> Settings::list(std::string_view group, std::string_view key) const
{
    std::vector<std::string> result;
    const std::optional<std::string> value = text(group, key);
    if (!value || value->empty()) {
        return result;
    }
    std::string current;
    for (size_t i = 0; i < value->size(); ++i) {
        const char c = (*value)[i];
        if (c == '\\' && i + 1 < value->size() && (*value)[i + 1] == ',') {
            current.push_back(',');
            ++i;
        } else if (c == ',') {
            result.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    result.push_back(current);
    return result;
}
}
