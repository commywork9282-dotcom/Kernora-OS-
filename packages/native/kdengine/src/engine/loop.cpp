// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "loop.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <ctime>
#include <sys/epoll.h>
#include <unistd.h>
#include <utility>

namespace kdengine
{
Nanoseconds monotonicNow()
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return Nanoseconds{now.tv_sec} * 1000000000 + now.tv_nsec;
}

struct Loop::Watch {
    int fd;
    Ready ready;
    bool dead = false;
};

Loop::Loop()
    : m_poll(epoll_create1(EPOLL_CLOEXEC))
{
}

Loop::~Loop()
{
    if (m_poll >= 0) {
        close(m_poll);
    }
}

bool Loop::valid() const
{
    return m_poll >= 0;
}

bool Loop::watch(int fd, uint32_t events, Ready ready)
{
    if (m_watches.contains(fd)) {
        return false;
    }
    auto watch = std::make_shared<Watch>(fd, std::move(ready));
    epoll_event event{};
    event.events = events;
    event.data.ptr = watch.get();
    if (epoll_ctl(m_poll, EPOLL_CTL_ADD, fd, &event) < 0) {
        return false;
    }
    m_watches.emplace(fd, std::move(watch));
    return true;
}

void Loop::change(int fd, uint32_t events)
{
    const auto at = m_watches.find(fd);
    if (at != m_watches.end()) {
        epoll_event event{};
        event.events = events;
        event.data.ptr = at->second.get();
        epoll_ctl(m_poll, EPOLL_CTL_MOD, fd, &event);
    }
}

void Loop::forget(int fd)
{
    const auto at = m_watches.find(fd);
    if (at != m_watches.end()) {
        at->second->dead = true;
        epoll_ctl(m_poll, EPOLL_CTL_DEL, fd, nullptr);
        m_watches.erase(at);
    }
}

uint64_t Loop::at(Nanoseconds when, Task task)
{
    m_timers.emplace(when, std::pair{++m_lastTimer, std::move(task)});
    return m_lastTimer;
}

void Loop::cancel(uint64_t timer)
{
    std::erase_if(m_timers, [timer](const auto &entry) {
        return entry.second.first == timer;
    });
}

void Loop::later(Task task)
{
    m_later.push_back(std::move(task));
}

void Loop::turn(Nanoseconds longest)
{
    Nanoseconds wait = m_later.empty() ? longest : 0;
    if (!m_timers.empty()) {
        const Nanoseconds left = std::max<Nanoseconds>(m_timers.begin()->first - monotonicNow(), 0);
        wait = wait < 0 ? left : std::min(wait, left);
    }
    const int milliseconds = wait < 0 ? -1 : static_cast<int>(std::min<Nanoseconds>((wait + 999999) / 1000000, 60000));

    std::array<epoll_event, 64> events;
    const int count = epoll_wait(m_poll, events.data(), static_cast<int>(events.size()), milliseconds);
    std::vector<std::pair<std::shared_ptr<Watch>, uint32_t>> ready;
    for (int i = 0; i < count; ++i) {
        for (const auto &[fd, watch] : m_watches) {
            if (watch.get() == events[i].data.ptr) {
                ready.emplace_back(watch, uint32_t{events[i].events});
                break;
            }
        }
    }
    for (const auto &[watch, what] : ready) {
        if (!watch->dead) {
            watch->ready(what);
        }
    }

    const Nanoseconds now = monotonicNow();
    while (!m_timers.empty() && m_timers.begin()->first <= now) {
        const Task task = std::move(m_timers.begin()->second.second);
        m_timers.erase(m_timers.begin());
        task();
    }
    const std::vector<Task> tasks = std::exchange(m_later, {});
    for (const Task &task : tasks) {
        task();
    }
}

int Loop::run()
{
    m_running = true;
    while (m_running) {
        turn(-1);
    }
    return m_code;
}

void Loop::stop(int code)
{
    m_code = code;
    m_running = false;
}
}
