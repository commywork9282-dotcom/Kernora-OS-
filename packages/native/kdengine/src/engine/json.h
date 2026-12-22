// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kdengine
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
    const List &list() const;
    std::optional<bool> flag() const;
    std::optional<double> number() const;
    std::optional<int> whole() const;
    std::string text() const;

private:
    Value m_value = nullptr;
};
}
