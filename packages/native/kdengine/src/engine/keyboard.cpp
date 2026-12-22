// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "keyboard.h"

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

namespace kdengine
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

uint32_t Keyboard::symbol(uint32_t key) const
{
    return xkb_state_key_get_one_sym(m_state, key + firstKey);
}

Modifiers Keyboard::change(uint32_t key, bool pressed)
{
    xkb_state_update_key(m_state, key + firstKey, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
    return {xkb_state_serialize_mods(m_state, XKB_STATE_MODS_DEPRESSED), xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LATCHED),
            xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED), xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_EFFECTIVE)};
}
}
