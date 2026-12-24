// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "server/desktop.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

struct xkb_context;
struct xkb_keymap;
struct xkb_state;

namespace kengine
{
class Keyboard
{
public:
    struct Layout {
        std::string rules;
        std::string model;
        std::string layout;
        std::string variant;
        std::string options;
        bool operator==(const Layout &) const = default;
    };

    static std::unique_ptr<Keyboard> make(const Layout &layout);
    ~Keyboard();
    Keyboard(const Keyboard &) = delete;
    Keyboard &operator=(const Keyboard &) = delete;

    int memory() const;
    uint32_t size() const;
    Modifiers modifiers() const;
    std::string layouts() const;
    bool selectLayout(uint32_t group);
    void setNumLock(bool enabled);
    Modifiers change(uint32_t key, bool pressed);
    uint32_t stickyModifier(uint32_t key) const;
    bool special(uint32_t key) const;
    std::optional<std::array<uint32_t, 5>> chord(std::string_view text) const;

private:
    Keyboard(xkb_context *context, xkb_keymap *keymap, xkb_state *state, int memory, uint32_t size);

    xkb_context *m_context;
    xkb_keymap *m_keymap;
    xkb_state *m_state;
    int m_memory;
    uint32_t m_size;
};
}
