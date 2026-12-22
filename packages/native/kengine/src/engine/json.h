// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kengine
{
class Json
{
public:
    using List = std::vector<Json>;
    using Members = std::vector<std::pair<std::string, Json>>;
    using Value = std::variant<std::nullptr_t, bool, double, std::string, List, Members>;

    Json() = default;
    Json(Value value);

    static std::optional<Json> parse(std::string_view text);

    const Json &operator[](std::string_view name) const;
    Json &operator[](std::string_view name);
    const List &list() const;
    List &items();
    bool isList() const;
    std::string dump() const;
    bool operator==(const Json &) const = default;
    std::optional<bool> flag() const;
    std::optional<double> number() const;
    std::optional<int> whole() const;
    std::string text() const;

private:
    void write(std::string &out, int level) const;

    Value m_value = nullptr;
};
}
