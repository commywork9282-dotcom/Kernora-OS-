// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "picker.h"

#include "desk.h"
#include "message.h"
#include "window.h"

#include <QTimer>

#include <algorithm>
#include <chrono>
#include <unistd.h>
#include <utility>

namespace desk
{
Picker::Picker(Desk &desk, Message &message)
    : m_desk(desk)
    , m_message(message)
{
    connect(&desk, &Desk::windowPicked, this, &Picker::picked);
}

bool Picker::busy() const
{
    return static_cast<bool>(m_done);
}

bool Picker::pick(Shape shape, Done done, const QString &message, const QString &icon)
{
    if (busy()) {
        return false;
    }
    m_done = std::move(done);
    m_told = !message.isEmpty();
    if (m_told) {
        m_message.show(message, icon);
    }
    m_desk.pickWindow(shape);
    return true;
}

void Picker::afterMessage(const std::function<void()> &run)
{
    using namespace std::chrono_literals;
    const auto there = [this] {
        return std::ranges::any_of(m_desk.windows(), [](const KWin::Window *window) {
            return window->isOnScreenDisplay() && window->pid() == getpid();
        });
    };
    if (!there()) {
        run();
        return;
    }
    auto *wait = new QTimer(this);
    wait->setSingleShot(true);
    const auto go = [wait, run] {
        wait->disconnect();
        wait->deleteLater();
        run();
    };
    connect(wait, &QTimer::timeout, wait, go);
    connect(&m_desk, &Desk::windowRemoved, wait, [there, go] {
        if (!there()) {
            go();
        }
    });
    wait->start(300ms);
}

void Picker::picked(KWin::Window *window, const QPointF &at)
{
    const Done done = std::exchange(m_done, nullptr);
    if (!done) {
        return;
    }
    if (m_told) {
        m_message.hide();
    }
    done(window, window || at != QPointF(-1, -1) ? std::optional<QPointF>(at) : std::nullopt);
}
}
