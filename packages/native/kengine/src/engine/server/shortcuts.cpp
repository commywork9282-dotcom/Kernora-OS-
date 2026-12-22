// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shortcuts.h"

#include "desktop.h"
#include "loop.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <utility>
#include <xkbcommon/xkbcommon.h>

namespace kengine
{
namespace
{
constexpr uint32_t keyKind = 1, tapKind = 2, buttonKind = 3, axisKind = 4;
constexpr uint32_t shift = 1, ctrl = 2, alt = 4, meta = 8, keypad = 16;
constexpr uint32_t keyOffset = 8;
constexpr uint32_t lockAllowed = 1u << 31;

uint32_t modifier(uint32_t sym)
{
    switch (sym) {
    case XKB_KEY_Shift_L: case XKB_KEY_Shift_R: return XKB_KEY_Shift_L;
    case XKB_KEY_Control_L: case XKB_KEY_Control_R: return XKB_KEY_Control_L;
    case XKB_KEY_Alt_L: case XKB_KEY_Alt_R: return XKB_KEY_Alt_L;
    case XKB_KEY_Meta_L: case XKB_KEY_Meta_R:
    case XKB_KEY_Super_L: case XKB_KEY_Super_R: return XKB_KEY_Super_L;
    default: return 0;
    }
}

bool hasLatin(xkb_keymap *map, xkb_layout_index_t group)
{
    for (auto key = xkb_keymap_min_keycode(map); key <= xkb_keymap_max_keycode(map); ++key) {
        const xkb_keysym_t *symbols = nullptr;
        if (xkb_keymap_key_get_syms_by_level(map, key, group, 0, &symbols) == 1
            && symbols[0] >= XKB_KEY_a && symbols[0] <= XKB_KEY_z) {
            return true;
        }
    }
    return false;
}

uint32_t upper(uint32_t sym)
{
    if (sym >= XKB_KEY_KP_Space && sym <= XKB_KEY_KP_Equal) {
        return sym;
    }
    const uint32_t unicode = xkb_keysym_to_utf32(sym);
    return xkb_keysym_to_upper(unicode ? xkb_utf32_to_keysym(unicode) : sym);
}

bool shiftChangesCase(uint32_t sym)
{
    return xkb_keysym_to_upper(sym) != xkb_keysym_to_lower(sym);
}
}

struct Shortcuts::Layout {
    std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> context{xkb_context_new(XKB_CONTEXT_NO_FLAGS), xkb_context_unref};
    std::unique_ptr<xkb_keymap, decltype(&xkb_keymap_unref)> map{nullptr, xkb_keymap_unref};
    std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state{nullptr, xkb_state_unref};
    std::unique_ptr<xkb_keymap, decltype(&xkb_keymap_unref)> fallback{nullptr, xkb_keymap_unref};
    std::vector<bool> latin;
    xkb_layout_index_t firstLatin = XKB_LAYOUT_INVALID;

    Layout(int fd, uint32_t size)
    {
        if (!context || fd < 0 || size < 2) {
            return;
        }
        void *text = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (text == MAP_FAILED) {
            return;
        }
        map.reset(xkb_keymap_new_from_buffer(context.get(), static_cast<const char *>(text), size - 1,
                                            XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
        munmap(text, size);
        if (!map) {
            return;
        }
        state.reset(xkb_state_new(map.get()));
        for (xkb_layout_index_t group = 0; group < xkb_keymap_num_layouts(map.get()); ++group) {
            latin.push_back(hasLatin(map.get(), group));
            if (latin.back() && firstLatin == XKB_LAYOUT_INVALID) {
                firstLatin = group;
            }
        }
        if (firstLatin == XKB_LAYOUT_INVALID) {
            const xkb_rule_names names{"evdev", "pc105", "us", "", ""};
            fallback.reset(xkb_keymap_new_from_names(context.get(), &names, XKB_KEYMAP_COMPILE_NO_FLAGS));
        }
    }

    uint32_t mods(const Modifiers &value)
    {
        if (!state) {
            return 0;
        }
        xkb_state_update_mask(state.get(), value.depressed, value.latched, value.locked, 0, 0, value.group);
        uint32_t result = 0;
        for (const auto &[name, bit] : std::array{
                 std::pair{XKB_MOD_NAME_SHIFT, shift}, std::pair{XKB_MOD_NAME_CTRL, ctrl},
                 std::pair{XKB_MOD_NAME_ALT, alt}, std::pair{XKB_MOD_NAME_LOGO, meta}}) {
            if (xkb_state_mod_name_is_active(state.get(), name, XKB_STATE_MODS_EFFECTIVE) > 0) {
                result |= bit;
            }
        }
        return result;
    }

    uint32_t latinSymbol(uint32_t key, uint32_t group) const
    {
        if (group >= latin.size() || latin[group]) {
            return 0;
        }
        const xkb_keysym_t *symbols = nullptr;
        auto *source = fallback ? fallback.get() : map.get();
        if (xkb_keymap_key_get_syms_by_level(source, key, fallback ? 0 : firstLatin, 0, &symbols) == 1
            && symbols[0] >= XKB_KEY_a && symbols[0] <= XKB_KEY_z) {
            return upper(symbols[0]);
        }
        return 0;
    }
};

Shortcuts::Shortcuts(std::function<void(Nanoseconds, uint32_t)> deliverModifier)
    : m_deliverModifier(std::move(deliverModifier))
{
}
Shortcuts::~Shortcuts() = default;

bool Shortcuts::replace(DeskWatcher &desk, Loop &loop, int keymap, uint32_t size, uint32_t delay, uint32_t interval,
                        std::span<const std::byte> table)
{
    if ((m_desk && m_desk != &desk) || table.size() % (4 * sizeof(uint32_t))) {
        return false;
    }
    std::map<Chord, uint32_t> next;
    std::set<uint32_t> lockTokens;
    while (!table.empty()) {
        std::array<uint32_t, 4> row;
        std::memcpy(row.data(), table.data(), sizeof(row));
        const auto [flags, symbol, mods, token] = row;
        const uint32_t kind = flags & ~lockAllowed;
        if (!symbol || !token || kind < keyKind || kind > axisKind || mods > (shift | ctrl | alt | meta | keypad)
            || (kind != keyKind && (mods & keypad))
            || (kind == tapKind && (mods || modifier(symbol) != symbol))
            || (kind == buttonKind && symbol > KEY_MAX) || (kind == axisKind && symbol > 4)) {
            return false;
        }
        if (!next.try_emplace({kind, symbol, mods}, token).second) {
            return false;
        }
        if (kind == keyKind && (flags & lockAllowed)) {
            lockTokens.insert(token);
        }
        table = table.subspan(sizeof(row));
    }
    if (!m_layout || (!m_layout->state && keymap >= 0)) {
        m_layout = std::make_unique<Layout>(keymap, size);
    }
    m_desk = &desk;
    m_loop = &loop;
    m_delay = delay;
    m_interval = interval;
    m_table = std::move(next);
    m_lockTokens = std::move(lockTokens);
    if (m_tap && match(m_tap->binding.chord).value_or(Held{}).token != m_tap->binding.token) {
        interrupt();
    }
    return true;
}

void Shortcuts::keyboardChanged(int keymap, uint32_t size, uint32_t delay, uint32_t interval)
{
    if (m_desk) {
        clearRepeat();
        m_layout = std::make_unique<Layout>(keymap, size);
        m_delay = delay;
        m_interval = interval;
    }
}

void Shortcuts::remove(const DeskWatcher &desk)
{
    if (m_desk != &desk) {
        return;
    }
    clearRepeat();
    if (m_tap) {
        m_keys.try_emplace(m_tap->code, std::nullopt);
        m_tap.reset();
    }
    m_table.clear();
    m_desk = nullptr;
    m_loop = nullptr;
    for (auto &[code, held] : m_keys) {
        held.reset();
    }
    for (auto &[code, held] : m_buttons) {
        held.reset();
    }
}

std::optional<Shortcuts::Held> Shortcuts::match(Chord chord) const
{
    const auto at = m_table.find(chord);
    return at == m_table.end() ? std::nullopt : std::optional(Held{chord, at->second});
}

void Shortcuts::interrupt()
{
    if (const auto tap = std::exchange(m_tap, std::nullopt)) {
        m_deliverModifier(tap->time, tap->code);
    }
}

void Shortcuts::inhibit()
{
    interrupt();
    clearRepeat();
}

void Shortcuts::lockTransition(bool locked)
{
    if (const auto tap = std::exchange(m_tap, std::nullopt)) {
        m_keys.try_emplace(tap->code, std::nullopt);
    }
    clearRepeat();
    for (auto &[code, held] : m_keys) {
        if (held) {
            send(held->token, 0);
            held.reset();
        }
    }
    for (auto &[code, held] : m_buttons) {
        if (held) {
            send(held->token, 0);
            held.reset();
        }
    }
    m_locked = locked;
}

void Shortcuts::send(uint32_t token, uint32_t phase)
{
    if (m_desk) {
        m_desk->shortcut(token, phase | (m_locked ? lockAllowed : 0));
    }
}

void Shortcuts::clearRepeat()
{
    if (m_timer) {
        m_loop->cancel(m_timer);
        m_timer = 0;
    }
}

void Shortcuts::armRepeat(uint32_t code, Nanoseconds delay)
{
    m_timer = m_loop->at(monotonicNow() + delay, [this, code] {
        m_timer = 0;
        const auto at = m_keys.find(code);
        if (at != m_keys.end() && at->second && match(at->second->chord).value_or(Held{}).token == at->second->token) {
            send(at->second->token, 2);
            armRepeat(code, Nanoseconds(m_interval) * 1000);
        }
    });
}

bool Shortcuts::key(Nanoseconds time, uint32_t code, bool pressed, const Modifiers &modifiers, bool blocked)
{
    if (!pressed) {
        m_down.erase(code);
        if (m_tap && m_tap->code == code) {
            if (!blocked) {
                const uint32_t token = std::exchange(m_tap, std::nullopt)->binding.token;
                send(token, 1);
                send(token, 0);
                return true;
            }
            interrupt();
        }
        const auto at = m_keys.find(code);
        if (at == m_keys.end()) {
            return false;
        }
        if (at->second) {
            send(at->second->token, 0);
        }
        m_keys.erase(at);
        return true;
    }
    const bool idle = m_down.empty() && m_buttonsDown.empty();
    if (!m_down.insert(code).second) {
        return m_keys.contains(code) || (m_tap && m_tap->code == code);
    }
    interrupt();
    clearRepeat();
    if (!m_desk || (blocked && !m_locked) || !m_layout->state || code > KEY_MAX) {
        return false;
    }
    const uint32_t mods = m_layout->mods(modifiers);
    const bool function = (code >= KEY_F1 && code <= KEY_F10) || code == KEY_F11 || code == KEY_F12;
    if ((mods & (ctrl | alt)) == (ctrl | alt) && function && (!(mods & shift) || code == KEY_F12)) {
        return false;
    }
    const uint32_t key = code + keyOffset;
    const auto sym = xkb_state_key_get_one_sym(m_layout->state.get(), key);
    if (const uint32_t tap = modifier(sym)) {
        if (!m_locked && idle && !mods) {
            if (const auto held = match({tapKind, tap, 0})) {
                m_tap = Tap{time, code, *held};
                return true;
            }
        }
        return false;
    }
    uint32_t chordMods = mods;
    if (sym >= XKB_KEY_KP_Space && sym <= XKB_KEY_KP_Equal) {
        chordMods |= keypad;
    }
    const auto shiftIndex = xkb_keymap_mod_get_index(m_layout->map.get(), XKB_MOD_NAME_SHIFT);
    if ((mods & shift) && sym != XKB_KEY_ISO_Left_Tab && !shiftChangesCase(sym) && shiftIndex != XKB_MOD_INVALID
        && xkb_state_mod_index_is_consumed2(m_layout->state.get(), key, shiftIndex, XKB_CONSUMED_MODE_GTK) > 0) {
        chordMods &= ~shift;
    }
    auto held = match({keyKind, upper(sym == XKB_KEY_ISO_Left_Tab ? XKB_KEY_Tab : sym), chordMods});
    if (!held) {
        if (const auto latin = m_layout->latinSymbol(key, modifiers.group)) {
            held = match({keyKind, latin, mods});
        }
    }
    if (!held || (m_locked && !m_lockTokens.contains(held->token))) {
        return false;
    }
    m_keys.emplace(code, held);
    send(held->token, 1);
    if (m_interval && xkb_keymap_key_repeats(m_layout->map.get(), key)) {
        armRepeat(code, Nanoseconds(m_delay) * 1000);
    }
    return true;
}

bool Shortcuts::button(uint32_t code, bool pressed, const Modifiers &modifiers, bool blocked)
{
    if (!pressed) {
        m_buttonsDown.erase(code);
        const auto at = m_buttons.find(code);
        if (at == m_buttons.end()) {
            return false;
        }
        if (at->second) {
            send(at->second->token, 0);
        }
        m_buttons.erase(at);
        return true;
    }
    if (!m_buttonsDown.insert(code).second) {
        return m_buttons.contains(code);
    }
    interrupt();
    if (m_desk && !blocked) {
        if (const auto held = match({buttonKind, code, m_layout->mods(modifiers)})) {
            m_buttons.emplace(code, held);
            send(held->token, 1);
            return true;
        }
    }
    return false;
}

bool Shortcuts::axis(bool horizontal, float value, const Modifiers &modifiers, bool blocked)
{
    if (!value) {
        return false;
    }
    interrupt();
    const uint32_t direction = (horizontal ? 3 : 1) + (value > 0);
    if (m_desk && !blocked) {
        if (const auto held = match({axisKind, direction, m_layout->mods(modifiers)})) {
            send(held->token, 1);
            send(held->token, 0);
            return true;
        }
    }
    return false;
}
}
