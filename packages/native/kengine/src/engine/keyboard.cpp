// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "keyboard.h"

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

namespace kengine
{
namespace
{
constexpr uint32_t firstKey = 8;

int sealedCopy(const char *text, size_t size)
{
    const int memory = memfd_create("kdp-keymap", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (memory < 0) {
        return -1;
    }
    size_t written = 0;
    while (written < size) {
        const ssize_t step = write(memory, text + written, size - written);
        if (step <= 0) {
            close(memory);
            return -1;
        }
        written += static_cast<size_t>(step);
    }
    if (fcntl(memory, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL) < 0) {
        close(memory);
        return -1;
    }
    return memory;
}
}

std::unique_ptr<Keyboard> Keyboard::make(const Layout &layout)
{
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!context) {
        return nullptr;
    }
    const xkb_rule_names names{layout.rules.c_str(), layout.model.c_str(), layout.layout.c_str(), layout.variant.c_str(), layout.options.c_str()};
    xkb_keymap *keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!keymap) {
        const xkb_rule_names plain{"evdev", "pc105", "us", "", ""};
        keymap = xkb_keymap_new_from_names(context, &plain, XKB_KEYMAP_COMPILE_NO_FLAGS);
    }
    xkb_state *state = keymap ? xkb_state_new(keymap) : nullptr;
    char *text = state ? xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1) : nullptr;
    const size_t size = text ? std::strlen(text) + 1 : 0;
    const int memory = text ? sealedCopy(text, size) : -1;
    std::free(text);
    if (memory < 0) {
        xkb_state_unref(state);
        xkb_keymap_unref(keymap);
        xkb_context_unref(context);
        return nullptr;
    }
    return std::unique_ptr<Keyboard>(new Keyboard(context, keymap, state, memory, static_cast<uint32_t>(size)));
}

Keyboard::Keyboard(xkb_context *context, xkb_keymap *keymap, xkb_state *state, int memory, uint32_t size)
    : m_context(context)
    , m_keymap(keymap)
    , m_state(state)
    , m_memory(memory)
    , m_size(size)
{
}

Keyboard::~Keyboard()
{
    close(m_memory);
    xkb_state_unref(m_state);
    xkb_keymap_unref(m_keymap);
    xkb_context_unref(m_context);
}

int Keyboard::memory() const
{
    return m_memory;
}

uint32_t Keyboard::size() const
{
    return m_size;
}

Modifiers Keyboard::modifiers() const
{
    return {xkb_state_serialize_mods(m_state, XKB_STATE_MODS_DEPRESSED), xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LATCHED),
            xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED), xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_EFFECTIVE)};
}

std::string Keyboard::layouts() const
{
    std::string names;
    const auto count = xkb_keymap_num_layouts(m_keymap);
    for (xkb_layout_index_t index = 0; index < count; ++index) {
        if (index) {
            names += '\n';
        }
        if (const char *name = xkb_keymap_layout_get_name(m_keymap, index)) {
            names += name;
        }
    }
    return names;
}

bool Keyboard::selectLayout(uint32_t group)
{
    if (group >= xkb_keymap_num_layouts(m_keymap)) {
        return false;
    }
    const Modifiers current = modifiers();
    xkb_state_update_mask(m_state, current.depressed, current.latched, current.locked, 0, 0, group);
    return true;
}

void Keyboard::setNumLock(bool enabled)
{
    const auto num = xkb_keymap_mod_get_index(m_keymap, XKB_MOD_NAME_NUM);
    if (num >= sizeof(xkb_mod_mask_t) * 8) {
        return;
    }
    const Modifiers current = modifiers();
    const xkb_mod_mask_t bit = xkb_mod_mask_t{1} << num;
    const xkb_mod_mask_t locked = enabled ? current.locked | bit : current.locked & ~bit;
    xkb_state_update_mask(m_state, current.depressed, current.latched, locked, 0, 0, current.group);
}

Modifiers Keyboard::change(uint32_t key, bool pressed)
{
    xkb_state_update_key(m_state, key + firstKey, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
    return modifiers();
}

uint32_t Keyboard::stickyModifier(uint32_t key) const
{
    const char *name = nullptr;
    switch (xkb_state_key_get_one_sym(m_state, key + firstKey)) {
    case XKB_KEY_Shift_L: case XKB_KEY_Shift_R: name = XKB_MOD_NAME_SHIFT; break;
    case XKB_KEY_Control_L: case XKB_KEY_Control_R: name = XKB_MOD_NAME_CTRL; break;
    case XKB_KEY_Alt_L: case XKB_KEY_Alt_R: name = XKB_MOD_NAME_ALT; break;
    case XKB_KEY_Meta_L: case XKB_KEY_Meta_R: case XKB_KEY_Super_L: case XKB_KEY_Super_R: name = XKB_MOD_NAME_LOGO; break;
    case XKB_KEY_ISO_Level3_Shift: case XKB_KEY_Mode_switch: name = "Mod5"; break;
    default: return 0;
    }
    const auto bit = xkb_keymap_mod_get_index(m_keymap, name);
    return bit < 32 ? 1u << bit : 0;
}

bool Keyboard::special(uint32_t key) const
{
    const xkb_keysym_t meaning = xkb_state_key_get_one_sym(m_state, key + firstKey);
    const auto within = [meaning](xkb_keysym_t first, xkb_keysym_t last) {
        return meaning >= first && meaning <= last;
    };
    if (within(XKB_KEY_dead_grave, XKB_KEY_dead_longsolidusoverlay) || within(XKB_KEY_Multi_key, 0xff3f) || meaning == XKB_KEY_Mode_switch) {
        return false;
    }
    if (meaning == XKB_KEY_KP_Space || meaning == XKB_KEY_KP_Equal || within(XKB_KEY_KP_Multiply, XKB_KEY_KP_9)) {
        return false;
    }
    return within(0xfe00, 0xfeff) || within(0xff00, 0xffff) || meaning >= 0x10000000;
}

std::optional<std::array<uint32_t, 5>> Keyboard::chord(std::string_view text) const
{
    std::array<uint32_t, 5> keys{};
    constexpr std::pair<std::string_view, uint32_t> alone[] = {
        {"Shift", KEY_LEFTSHIFT}, {"Ctrl", KEY_LEFTCTRL}, {"Control", KEY_LEFTCTRL}, {"Alt", KEY_LEFTALT}, {"Meta", KEY_LEFTMETA},
    };
    for (const auto &[name, code] : alone) {
        if (text == name) {
            keys.back() = code;
            return keys;
        }
    }
    bool keypad = false;
    while (text.size() > 1) {
        const auto plus = text.find('+');
        if (plus == text.npos) {
            break;
        }
        const auto mod = text.substr(0, plus);
        if (mod == "Shift") {
            keys[0] = KEY_LEFTSHIFT;
        } else if (mod == "Ctrl") {
            keys[1] = KEY_LEFTCTRL;
        } else if (mod == "Alt") {
            keys[2] = KEY_LEFTALT;
        } else if (mod == "Meta") {
            keys[3] = KEY_LEFTMETA;
        } else if (mod == "Num") {
            keypad = true;
        } else {
            return std::nullopt;
        }
        text.remove_prefix(plus + 1);
    }
    constexpr std::pair<std::string_view, std::string_view> names[] = {
        {"Esc", "Escape"}, {"Backspace", "BackSpace"}, {"Del", "Delete"}, {"Ins", "Insert"},
        {"PgUp", "Page_Up"}, {"PgDown", "Page_Down"}, {"Space", "space"}, {"Print", "Print"},
        {"CapsLock", "Caps_Lock"}, {"ScrollLock", "Scroll_Lock"}, {"NumLock", "Num_Lock"}, {"Backtab", "ISO_Left_Tab"},
        {"Volume Up", "XF86AudioRaiseVolume"}, {"Volume Down", "XF86AudioLowerVolume"}, {"Volume Mute", "XF86AudioMute"},
        {"Media Play", "XF86AudioPlay"}, {"Media Stop", "XF86AudioStop"}, {"Media Next", "XF86AudioNext"},
        {"Media Previous", "XF86AudioPrev"}, {"Media Pause", "XF86AudioPause"},
    };
    for (const auto &[portable, xkb] : names) {
        if (text == portable) {
            text = xkb;
            break;
        }
    }
    std::string name(text);
    if (keypad) {
        if (text == "+" || text == "-" || text == "*" || text == "/" || text == ".") {
            name = text == "+" ? "Add" : text == "-" ? "Subtract" : text == "*" ? "Multiply" : text == "/" ? "Divide" : "Decimal";
        }
        name.insert(0, "KP_");
    }
    const auto symbol = xkb_keysym_to_lower(!keypad && text.size() == 1
        ? xkb_utf32_to_keysym(static_cast<unsigned char>(text.front())) : xkb_keysym_from_name(name.c_str(), XKB_KEYSYM_CASE_INSENSITIVE));
    if (!symbol) {
        return std::nullopt;
    }
    const auto layout = modifiers().group;
    const auto last = std::min<xkb_keycode_t>(xkb_keymap_max_keycode(m_keymap), KEY_MAX + firstKey);
    for (xkb_level_index_t level = 0; level < 2; ++level) {
        for (auto code = std::max(firstKey, xkb_keymap_min_keycode(m_keymap)); code <= last; ++code) {
            const xkb_keysym_t *syms = nullptr;
            const auto group = xkb_state_key_get_layout(m_state, code);
            const int count = xkb_keymap_key_get_syms_by_level(m_keymap, code, group == XKB_LAYOUT_INVALID ? layout : group, level, &syms);
            for (int i = 0; i < count; ++i) {
                if (xkb_keysym_to_lower(syms[i]) == symbol) {
                    if (level && !keypad) {
                        keys[0] = KEY_LEFTSHIFT;
                    }
                    keys.back() = code - firstKey;
                    return keys;
                }
            }
        }
    }
    return std::nullopt;
}
}
