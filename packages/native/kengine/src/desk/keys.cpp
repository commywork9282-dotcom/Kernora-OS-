// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "keys.h"

#include "desk.h"

#include <QCoreApplication>
#include <QtGui/private/qxkbcommon_p.h>

#include <sys/mman.h>
#include <xkbcommon/xkbcommon.h>

#include <utility>

namespace desk
{
namespace
{
constexpr uint32_t keyOffset = 8;
constexpr uint32_t largestKeymap = 1 << 22;
Keys *theKeys = nullptr;
}

void tellFocus(QWindow &window, QEvent::Type type, Qt::FocusReason reason)
{
    QFocusEvent event(type, reason);
    QCoreApplication::sendEvent(&window, &event);
}

void Keys::Forget::operator()(xkb_context *context) const
{
    xkb_context_unref(context);
}

void Keys::Forget::operator()(xkb_keymap *keymap) const
{
    xkb_keymap_unref(keymap);
}

void Keys::Forget::operator()(xkb_state *state) const
{
    xkb_state_unref(state);
}

Keys::Keys(Desk &desk)
    : m_desk(desk)
    , m_context(xkb_context_new(XKB_CONTEXT_NO_FLAGS))
{
    theKeys = this;
    connect(&desk, &Desk::keymapGiven, this, &Keys::read);
    connect(&desk, &Desk::repeatGiven, this, [this](uint32_t delay, uint32_t interval) {
        m_delay = static_cast<int>(delay);
        m_interval = static_cast<int>(interval);
    });
    connect(&desk, &Desk::keyGiven, this, &Keys::press);
    connect(&desk, &Desk::modifiersGiven, this, [this](uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
        if (m_state) {
            xkb_state_update_mask(m_state.get(), depressed, latched, locked, 0, 0, group);
        }
        if (m_taker) {
            m_taker->modifiers(modifiers());
        }
    });
    connect(&desk, &Desk::keysHeld, this, [this](bool on, const QList<uint32_t> &pressed) {
        if (on) {
            for (const uint32_t code : pressed) {
                repeat(code);
            }
        } else {
            m_repeat.stop();
            if (KeyTaker *taker = std::exchange(m_taker, nullptr)) {
                taker->keysLost();
            }
        }
    });
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        m_repeat.setInterval(m_interval);
        send(m_repeated, true, true);
    });
}

Keys::~Keys()
{
    theKeys = nullptr;
}

Keys *Keys::get()
{
    return theKeys;
}

bool Keys::hold(KeyTaker &taker, Hold how)
{
    if (m_taker && m_taker != &taker) {
        return false;
    }
    m_taker = &taker;
    m_desk.holdKeys(static_cast<uint32_t>(how));
    return true;
}

void Keys::drop(KeyTaker &taker)
{
    if (m_taker == &taker) {
        m_taker = nullptr;
        m_repeat.stop();
        m_desk.holdKeys(0);
    }
}

Qt::KeyboardModifiers Keys::modifiers() const
{
    return m_state ? QXkbCommon::modifiers(m_state.get()) : Qt::KeyboardModifiers();
}

void Keys::read(int memory, uint32_t size)
{
    if (!size || size > largestKeymap || !m_context) {
        return;
    }
    void *text = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, memory, 0);
    if (text == MAP_FAILED) {
        return;
    }
    const size_t length = strnlen(static_cast<const char *>(text), size);
    std::unique_ptr<xkb_keymap, Forget> keymap(xkb_keymap_new_from_buffer(m_context.get(), static_cast<const char *>(text), length, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
    munmap(text, size);
    if (keymap) {
        m_state.reset(xkb_state_new(keymap.get()));
        m_keymap = std::move(keymap);
    }
}

void Keys::press(uint32_t code, bool pressed)
{
    if (pressed) {
        repeat(code);
    } else if (code == m_repeated) {
        m_repeat.stop();
    }
    send(code, pressed, false);
}

void Keys::repeat(uint32_t code)
{
    if (m_keymap && m_interval > 0 && xkb_keymap_key_repeats(m_keymap.get(), code + keyOffset)) {
        m_repeated = code;
        m_repeat.start(m_delay);
    }
}

void Keys::send(uint32_t code, bool pressed, bool again)
{
    if (!m_taker || !m_state) {
        return;
    }
    const xkb_keycode_t key = code + keyOffset;
    const xkb_keysym_t symbol = xkb_state_key_get_one_sym(m_state.get(), key);
    const Qt::KeyboardModifiers now = QXkbCommon::modifiers(m_state.get(), symbol);
    const int meaning = QXkbCommon::keysymToQtKey(symbol, now, m_state.get(), key, true);
    QKeyEvent event(pressed ? QEvent::KeyPress : QEvent::KeyRelease, meaning, now, key, symbol, 0, QXkbCommon::lookupString(m_state.get(), key), again);
    event.setAccepted(false);
    m_taker->key(event);
}
}
