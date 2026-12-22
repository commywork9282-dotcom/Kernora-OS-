// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge.h"

#include <chrono>
#include <functional>
#include <string>
#include <sys/types.h>

namespace bridge
{
class Helper
{
public:
    Helper(Bridge &bridge, std::string program, std::function<void()> settled);
    ~Helper();
    Helper(const Helper &) = delete;
    Helper &operator=(const Helper &) = delete;

    void start();
    bool ended(pid_t process);

private:
    using Clock = std::chrono::steady_clock;

    static int told(int fd, uint32_t mask, void *data);
    static int timeUp(void *data);
    void settle();
    void wake(std::chrono::milliseconds after);

    Bridge &m_bridge;
    std::string m_program;
    std::function<void()> m_settled;
    wl_event_source *m_timer = nullptr;
    wl_event_source *m_word = nullptr;
    pid_t m_process = -1;
    Clock::time_point m_started;
    std::chrono::milliseconds m_pause{0};
};

pid_t launch(char *const *program, const std::string &display, int socket = -1, int word = -1);
}
