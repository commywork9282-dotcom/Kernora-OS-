// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QKeyEvent>
#include <QObject>
#include <QTimer>
#include <QWindow>

#include <memory>

struct xkb_context;
struct xkb_keymap;
struct xkb_state;

namespace desk
{
class Desk;

void tellFocus(QWindow &window, QEvent::Type type, Qt::FocusReason reason);

class KeyTaker
{
public:
    virtual ~KeyTaker() = default;
    virtual void key(QKeyEvent &event) = 0;
    virtual void modifiers(Qt::KeyboardModifiers now) = 0;
    virtual void keysLost() = 0;
};

class Keys final : public QObject
{
    Q_OBJECT

public:
    enum class Hold : uint32_t {
        AfterShortcuts = 1,
        Everything,
    };

    explicit Keys(Desk &desk);
    ~Keys() override;
    static Keys *get();

    bool hold(KeyTaker &taker, Hold how);
    void drop(KeyTaker &taker);
    Qt::KeyboardModifiers modifiers() const;

private:
    struct Forget {
        void operator()(xkb_context *context) const;
        void operator()(xkb_keymap *keymap) const;
        void operator()(xkb_state *state) const;
    };

    void read(int memory, uint32_t size);
    void press(uint32_t code, bool pressed);
    void repeat(uint32_t code);
    void send(uint32_t code, bool pressed, bool again);

    Desk &m_desk;
    KeyTaker *m_taker = nullptr;
    std::unique_ptr<xkb_context, Forget> m_context;
    std::unique_ptr<xkb_keymap, Forget> m_keymap;
    std::unique_ptr<xkb_state, Forget> m_state;
    QTimer m_repeat;
    uint32_t m_repeated = 0;
    int m_delay = 600;
    int m_interval = 40;
};
}
