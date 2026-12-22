// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motion.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace kdengine
{
Nanoseconds monotonicNow();

class Loop
{
public:
    using Ready = std::function<void(uint32_t events)>;
    using Task = std::function<void()>;

    Loop();
    ~Loop();
    Loop(const Loop &) = delete;
    Loop &operator=(const Loop &) = delete;

    bool valid() const;
    bool watch(int fd, uint32_t events, Ready ready);
    void change(int fd, uint32_t events);
    void forget(int fd);
    uint64_t at(Nanoseconds when, Task task);
    void cancel(uint64_t timer);
    void later(Task task);
    void turn(Nanoseconds longest);
    int run();
    void stop(int code);

private:
    struct Watch;

    int m_poll = -1;
    std::map<int, std::shared_ptr<Watch>> m_watches;
    std::multimap<Nanoseconds, std::pair<uint64_t, Task>> m_timers;
    std::vector<Task> m_later;
    uint64_t m_lastTimer = 0;
    int m_code = 0;
    bool m_running = false;
};
}
