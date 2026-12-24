// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "loop.h"

#include <systemd/sd-bus.h>
#include <sys/types.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kengine::drm
{
class Fd
{
public:
    explicit Fd(int fd = -1) : m_fd(fd) {}
    ~Fd();
    Fd(Fd &&from) noexcept;
    Fd &operator=(Fd &&from) noexcept;

    int get() const { return m_fd; }
    int release();
    explicit operator bool() const { return m_fd >= 0; }

private:
    int m_fd;
};

enum class DevicePause { Requested, Forced, Gone };

class Session
{
public:
    ~Session();

    bool open(Loop &loop, std::function<void(bool)> active,
              std::function<void(dev_t, DevicePause)> paused, std::function<void(dev_t, Fd)> resumed,
              std::function<void()> failed);
    bool active() const { return m_active; }
    const std::string &seat() const { return m_seat; }
    Fd take(dev_t device, bool &paused);
    void release(dev_t device);
    void switchTo(unsigned console);
    void stopWatching();
    void close();

private:
    struct Change {
        enum Kind { Active, ReadActive, Pause, Resume } kind;
        dev_t device = 0;
        bool flag = false;
        Fd fd;
        DevicePause pause = DevicePause::Forced;
    };

    static int signal(sd_bus_message *message, void *data, sd_bus_error *);
    bool readActive();
    void dispatch();
    void updateWatch();
    void send(const char *method, const char *path, const char *interface, const char *types,
              unsigned first = 0, unsigned second = 0);
    void reportFailure();

    sd_bus *m_bus = nullptr;
    Loop *m_loop = nullptr;
    int m_fd = -1;
    uint64_t m_timer = 0;
    bool m_control = false;
    std::optional<dev_t> m_acknowledging;
    bool m_releaseAfterAck = false;
    std::map<dev_t, int> m_leaving;
    bool m_active = false;
    std::string m_path;
    std::string m_seat;
    std::string m_seatPath;
    std::vector<Change> m_changes;
    std::function<void(bool)> m_onActive;
    std::function<void(dev_t, DevicePause)> m_onPause;
    std::function<void(dev_t, Fd)> m_onResume;
    std::function<void()> m_onFailure;
};
}
