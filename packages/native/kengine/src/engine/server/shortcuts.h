// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motion.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <vector>

namespace kengine
{
class DeskWatcher;
class Loop;
struct Modifiers;

class Shortcuts
{
public:
    explicit Shortcuts(std::function<void(Nanoseconds, uint32_t)> deliverModifier);
    ~Shortcuts();

    bool replace(DeskWatcher &desk, Loop &loop, int keymap, uint32_t size, uint32_t delay, uint32_t interval,
                 std::span<const std::byte> table);
    void remove(const DeskWatcher &desk);
    void keyboardChanged(int keymap, uint32_t size, uint32_t delay, uint32_t interval);
    bool key(Nanoseconds time, uint32_t code, bool pressed, const Modifiers &modifiers, bool blocked);
    bool button(uint32_t code, bool pressed, const Modifiers &modifiers, bool blocked);
    bool axis(bool horizontal, float value, const Modifiers &modifiers, bool blocked);
    void interrupt();
    void inhibit();
    void lockTransition(bool locked);

private:
    struct Chord {
        uint32_t kind;
        uint32_t symbol;
        uint32_t modifiers;
        auto operator<=>(const Chord &) const = default;
    };
    struct Held {
        Chord chord;
        uint32_t token;
    };
    struct Tap {
        Nanoseconds time;
        uint32_t code;
        Held binding;
    };
    struct Layout;
    std::optional<Held> match(Chord chord) const;
    void clearRepeat();
    void armRepeat(uint32_t code, Nanoseconds delay);
    void send(uint32_t token, uint32_t phase);

    std::unique_ptr<Layout> m_layout;
    DeskWatcher *m_desk = nullptr;
    Loop *m_loop = nullptr;
    std::map<Chord, uint32_t> m_table;
    std::set<uint32_t> m_lockTokens;
    bool m_locked = false;
    std::map<uint32_t, std::optional<Held>> m_keys;
    std::map<uint32_t, std::optional<Held>> m_buttons;
    std::set<uint32_t> m_down;
    std::set<uint32_t> m_buttonsDown;
    std::optional<Tap> m_tap;
    std::function<void(Nanoseconds, uint32_t)> m_deliverModifier;
    uint64_t m_timer = 0;
    uint32_t m_delay = 0;
    uint32_t m_interval = 0;
};
}
