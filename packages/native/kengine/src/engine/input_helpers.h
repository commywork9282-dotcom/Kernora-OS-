// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "server/tablets.h"

#include <wire.h>

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>

namespace kengine
{
class Keyboard;
class Loop;
struct Modifiers;

class InputHelpers
{
public:
    enum Source { Mouse, Pad, Pen };
    enum Target { Disabled, Key, Pointer, Tool };
    struct Binding {
        Target target = Disabled;
        uint32_t code = 0;
        std::array<uint32_t, 5> keys{};
        TabletEvent tool;
        Point point;
    };

    explicit InputHelpers(Loop &loop);
    ~InputHelpers();
    void start(std::function<void()> changed);
    bool key(Nanoseconds time, uint32_t code, bool pressed);
    void sticky(uint32_t modifier, bool pressed);
    void apply(Modifiers &modifiers) const;
    void clearSticky();
    std::optional<Binding> button(const Keyboard &keyboard, Source source, std::string_view name, const TabletEvent &event);
    void tablet(const TabletEvent &event);
    void releaseTablet(uint32_t device, uint32_t tool, const std::function<void(const Binding &)> &release);

private:
    using Trigger = std::tuple<Source, std::string, uint32_t>;
    using Held = std::tuple<Source, uint32_t, uint32_t, uint32_t>;
    struct Action {
        Target target;
        uint32_t code = 0;
        uint32_t modifiers = 0;
        std::string key;
    };

    void watch();
    void ready();
    void load();
    std::optional<Binding> bind(const Keyboard &keyboard, Source source, std::string_view name, uint32_t code) const;

    Loop &m_loop;
    kdp::UniqueFd m_watch;
    std::map<int, std::map<std::string, bool, std::less<>>> m_names;
    std::function<void()> m_changed;
    std::map<Trigger, Action> m_actions;
    std::map<Held, std::optional<Binding>> m_held;
    TabletEvent m_pen;
    uint32_t m_latched = 0;
    uint32_t m_locked = 0;
    uint32_t m_pressedModifiers = 0;
    bool m_sticky = false;
    bool m_lock = false;
    bool m_autoOff = false;
    bool m_turnedOff = false;
    Nanoseconds m_delay = 0;
    std::map<uint32_t, Nanoseconds> m_last;
    std::set<uint32_t> m_rejected;
};
}
