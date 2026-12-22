// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "clipboard.h"

#include <algorithm>
#include <utility>

namespace kdengine
{
Clipboard::Clipboard(std::function<void(Kind)> changed)
    : m_changed(std::move(changed))
{
}

bool Clipboard::known(uint32_t kind)
{
    return std::ranges::find(kinds, kind) != kinds.end();
}

void Clipboard::replace(Kind kind, Held held)
{
    if (held.owner && ++m_lastNumber == 0) {
        ++m_lastNumber;
    }
    held.offer.number = held.owner ? m_lastNumber : 0;
    const Held old = std::exchange(m_held[kind - 1], std::move(held));
    if (old.owner && !(old.owner == m_held[kind - 1].owner && old.source == m_held[kind - 1].source)) {
        old.owner->selectionCancelled(old.source);
    }
    m_changed(kind);
}

void Clipboard::set(Kind kind, SelectionOwner &owner, uint32_t source, const std::vector<std::string> &types)
{
    Held held{&owner, source, types, {}};
    for (const std::string &type : types) {
        held.offer.types += (held.offer.types.empty() ? "" : "\n") + type;
    }
    replace(kind, std::move(held));
}

void Clipboard::clear(Kind kind)
{
    if (m_held[kind - 1].owner) {
        replace(kind, {});
    }
}

void Clipboard::forget(const SelectionOwner &owner)
{
    for (const Kind kind : kinds) {
        if (m_held[kind - 1].owner == &owner) {
            m_held[kind - 1] = {};
            m_changed(kind);
        }
    }
}

void Clipboard::forget(const SelectionOwner &owner, uint32_t source)
{
    for (const Kind kind : kinds) {
        if (m_held[kind - 1].owner == &owner && m_held[kind - 1].source == source) {
            m_held[kind - 1] = {};
            m_changed(kind);
        }
    }
}

const Clipboard::Offer &Clipboard::offer(Kind kind) const
{
    return m_held[kind - 1].offer;
}

void Clipboard::receive(Kind kind, uint32_t number, std::string_view type, kdp::UniqueFd to) const
{
    const Held &held = m_held[kind - 1];
    if (held.owner && held.offer.number == number && std::ranges::find(held.types, type) != held.types.end()) {
        held.owner->selectionWanted(held.source, type, std::move(to));
    }
}
}
