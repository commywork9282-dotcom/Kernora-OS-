// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "keyboard.h"

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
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
}
