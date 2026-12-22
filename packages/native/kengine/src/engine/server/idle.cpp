// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "idle.h"

#include "../loop.h"
#include "desktop.h"

#include <algorithm>

namespace kengine
{
Idle::Idle(Loop &loop, Desktop &desktop)
    : m_loop(loop)
    , m_desktop(desktop)
{
    m_desktop.watchVisibility([this] { visibilityChanged(); });
}

Idle::~Idle()
{
    m_desktop.watchVisibility({});
    m_loop.cancel(m_timer);
    m_loop.cancel(m_visibility);
}

uint64_t Idle::watch(uint32_t milliseconds, bool inputOnly, std::function<void(bool)> notify)
{
    const auto now = monotonicNow();
    const uint64_t id = ++m_next;
    const auto timeout = Nanoseconds{milliseconds} * 1000000;
    m_watches.emplace(id, Watch{now, timeout, inputOnly, std::move(notify)});
    if (inputOnly || !m_blocked) {
        schedule(now + timeout);
    }
    return id;
}

uint64_t Idle::inhibit(LayerId layer)
{
    const uint64_t id = ++m_next;
    m_inhibitors.emplace(id, layer);
    visibilityChanged();
    return id;
}

void Idle::layerGone(LayerId layer)
{
    if (std::erase_if(m_inhibitors, [layer](const auto &entry) { return entry.second == layer; })) {
        checkVisibility();
    }
}

void Idle::remove(uint64_t id)
{
    if (m_inhibitors.erase(id)) {
        visibilityChanged();
    }
    m_asleep.erase(id);
    m_watches.erase(id);
}

void Idle::schedule(Nanoseconds when)
{
    if (m_timer && m_deadline <= when) {
        return;
    }
    m_loop.cancel(m_timer);
    m_deadline = when;
    m_timer = m_loop.at(when, [this] { checkTimeouts(); });
}

void Idle::checkTimeouts()
{
    m_timer = 0;
    const auto now = monotonicNow();
    for (const auto &[id, watch] : m_watches) {
        if ((!watch.inputOnly && m_blocked) || m_asleep.contains(id)) {
            continue;
        }
        const auto start = std::max({watch.since, m_input, watch.inputOnly ? Nanoseconds{0} : m_uninhibited});
        const auto deadline = start + watch.timeout;
        if (deadline <= now) {
            m_asleep.insert(id);
            watch.notify(true);
        } else {
            schedule(deadline);
        }
    }
}

void Idle::resume(bool input)
{
    for (auto at = m_asleep.begin(); at != m_asleep.end();) {
        const auto &watch = m_watches.at(*at);
        if (input || !watch.inputOnly) {
            at = m_asleep.erase(at);
            watch.notify(false);
        } else {
            ++at;
        }
    }
}

void Idle::activity()
{
    m_input = monotonicNow();
    if (!m_asleep.empty()) {
        resume(true);
        schedule(m_input);
    }
}

void Idle::visibilityChanged()
{
    if (!m_visibility && (!m_inhibitors.empty() || m_blocked)) {
        m_visibility = m_loop.at(monotonicNow(), [this] {
            m_visibility = 0;
            checkVisibility();
        });
    }
}

void Idle::checkVisibility()
{
    const bool blocked = std::ranges::any_of(m_inhibitors, [this](const auto &entry) {
        return m_desktop.idleVisible(entry.second);
    });
    if (blocked == m_blocked) {
        return;
    }
    m_blocked = blocked;
    if (blocked) {
        resume(false);
    } else {
        m_uninhibited = monotonicNow();
        schedule(m_uninhibited);
    }
}
}
