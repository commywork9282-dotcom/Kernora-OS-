// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "wire.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace kdengine
{
class SelectionOwner
{
public:
    virtual ~SelectionOwner() = default;
    virtual void selectionWanted(uint32_t source, std::string_view type, kdp::UniqueFd to) = 0;
    virtual void selectionCancelled(uint32_t source) = 0;
};

class Clipboard
{
public:
    enum Kind : uint32_t {
        Copied = 1,
        Marked = 2,
    };
    static constexpr std::array kinds = {Copied, Marked};

    struct Offer {
        uint32_t number = 0;
        std::string types;
    };

    explicit Clipboard(std::function<void(Kind)> changed);

    static bool known(uint32_t kind);
    void set(Kind kind, SelectionOwner &owner, uint32_t source, const std::vector<std::string> &types);
    void clear(Kind kind);
    void forget(const SelectionOwner &owner);
    void forget(const SelectionOwner &owner, uint32_t source);
    const Offer &offer(Kind kind) const;
    void receive(Kind kind, uint32_t number, std::string_view type, kdp::UniqueFd to) const;

private:
    struct Held {
        SelectionOwner *owner = nullptr;
        uint32_t source = 0;
        std::vector<std::string> types;
        Offer offer;
    };
    void replace(Kind kind, Held held);

    std::function<void(Kind)> m_changed;
    std::array<Held, kinds.size()> m_held;
    uint32_t m_lastNumber = 0;
};
}
