// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "json.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdint>

namespace kdengine
{
namespace
{
constexpr int deepest = 64;

class Reader
{
public:
    explicit Reader(std::string_view text)
        : m_rest(text)
    {
    }

    std::optional<Json> whole()
    {
        std::optional<Json> value = read(0);
        space();
        return m_rest.empty() ? value : std::nullopt;
    }

private:
    void space()
    {
        m_rest.remove_prefix(std::min(m_rest.find_first_not_of(" \t\r\n"), m_rest.size()));
    }

    bool take(std::string_view word)
    {
        space();
        if (!m_rest.starts_with(word)) {
            return false;
        }
        m_rest.remove_prefix(word.size());
        return true;
    }

    std::optional<Json> read(int depth)
    {
        if (depth > deepest) {
            return {};
        }
        if (take("{")) {
            return members(depth);
        }
        if (take("[")) {
            return list(depth);
        }
        if (take("\"")) {
            std::optional<std::string> value = text();
            return value ? std::optional<Json>(Json::Value(std::move(*value))) : std::nullopt;
        }
        if (take("true")) {
            return Json(Json::Value(true));
        }
        if (take("false")) {
            return Json(Json::Value(false));
        }
        if (take("null")) {
            return Json();
        }
        return number();
    }

    std::optional<Json> members(int depth)
    {
        Json::Members found;
        if (take("}")) {
            return Json(std::move(found));
        }
        do {
            std::optional<std::string> name = take("\"") ? text() : std::nullopt;
            if (!name || !take(":")) {
                return {};
            }
            std::optional<Json> value = read(depth + 1);
            if (!value) {
                return {};
            }
            found.emplace_back(std::move(*name), std::move(*value));
        } while (take(","));
        return take("}") ? std::optional<Json>(std::move(found)) : std::nullopt;
    }

    std::optional<Json> list(int depth)
    {
        Json::List found;
        if (take("]")) {
            return Json(std::move(found));
        }
        do {
            std::optional<Json> value = read(depth + 1);
            if (!value) {
                return {};
            }
            found.push_back(std::move(*value));
        } while (take(","));
        return take("]") ? std::optional<Json>(std::move(found)) : std::nullopt;
    }

    std::optional<Json> number()
    {
        const size_t size = std::min(m_rest.find_first_not_of("+-.0123456789eE"), m_rest.size());
        double value = 0;
        const auto [end, error] = std::from_chars(m_rest.data(), m_rest.data() + size, value);
        if (error != std::errc() || end != m_rest.data() + size || !std::isfinite(value)) {
            return {};
        }
        m_rest.remove_prefix(size);
        return Json(Json::Value(value));
    }

    std::optional<uint32_t> unit()
    {
        uint32_t value = 0;
        if (m_rest.size() < 4) {
            return {};
        }
        const auto [end, error] = std::from_chars(m_rest.data(), m_rest.data() + 4, value, 16);
        if (error != std::errc() || end != m_rest.data() + 4) {
            return {};
        }
        m_rest.remove_prefix(4);
        return value;
    }

    static void append(std::string &to, uint32_t letter)
    {
        if (letter < 0x80) {
            to += static_cast<char>(letter);
            return;
        }
        const int more = letter < 0x800 ? 1 : letter < 0x10000 ? 2 : 3;
        constexpr uint32_t marks[] = {0, 0xC0, 0xE0, 0xF0};
        to += static_cast<char>(marks[more] | letter >> 6 * more);
        for (int part = more - 1; part >= 0; --part) {
            to += static_cast<char>(0x80 | (letter >> 6 * part & 0x3F));
        }
    }

    std::optional<std::string> text()
    {
        std::string found;
        while (!m_rest.empty()) {
            const char letter = m_rest.front();
            m_rest.remove_prefix(1);
            if (letter == '"') {
                return found;
            }
            if (static_cast<unsigned char>(letter) < 0x20) {
                return {};
            }
            if (letter != '\\') {
                found += letter;
                continue;
            }
            if (m_rest.empty()) {
                return {};
            }
            const char mark = m_rest.front();
            m_rest.remove_prefix(1);
            constexpr std::string_view marks = "\"\\/bfnrt";
            constexpr std::string_view meant = "\"\\/\b\f\n\r\t";
            if (const size_t at = marks.find(mark); at != std::string_view::npos) {
                found += meant[at];
                continue;
            }
            std::optional<uint32_t> value = mark == 'u' ? unit() : std::nullopt;
            if (value && *value >= 0xD800 && *value < 0xDC00 && m_rest.starts_with("\\u")) {
                m_rest.remove_prefix(2);
                const std::optional<uint32_t> second = unit();
                if (!second || *second < 0xDC00 || *second > 0xDFFF) {
                    return {};
                }
                value = 0x10000 + ((*value - 0xD800) << 10) + (*second - 0xDC00);
            }
            if (!value || (*value >= 0xD800 && *value <= 0xDFFF)) {
                return {};
            }
            append(found, *value);
        }
        return {};
    }

    std::string_view m_rest;
};
}

Json::Json(Value value)
    : m_value(std::move(value))
{
}

std::optional<Json> Json::parse(std::string_view text)
{
    return Reader(text).whole();
}

const Json &Json::operator[](std::string_view name) const
{
    static const Json nothing;
    if (const auto *members = std::get_if<Members>(&m_value)) {
        const auto at = std::ranges::find(*members, name, [](const auto &member) -> std::string_view {
            return member.first;
        });
        return at == members->end() ? nothing : at->second;
    }
    return nothing;
}

const Json::List &Json::list() const
{
    static const List nothing;
    const auto *found = std::get_if<List>(&m_value);
    return found ? *found : nothing;
}

std::optional<bool> Json::flag() const
{
    const auto *found = std::get_if<bool>(&m_value);
    return found ? std::optional(*found) : std::nullopt;
}

std::optional<double> Json::number() const
{
    const auto *found = std::get_if<double>(&m_value);
    return found ? std::optional(*found) : std::nullopt;
}

std::optional<int> Json::whole() const
{
    const std::optional<double> found = number();
    return found && *found == std::floor(*found) && std::abs(*found) <= INT_MAX ? std::optional(static_cast<int>(*found)) : std::nullopt;
}

std::string Json::text() const
{
    const auto *found = std::get_if<std::string>(&m_value);
    return found ? *found : std::string();
}
}
