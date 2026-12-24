// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "session.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>

namespace kengine::drm
{
namespace
{
constexpr char service[] = "org.freedesktop.login1";
constexpr char manager[] = "org.freedesktop.login1.Manager";
constexpr char session[] = "org.freedesktop.login1.Session";
constexpr char seatInterface[] = "org.freedesktop.login1.Seat";
constexpr char properties[] = "org.freedesktop.DBus.Properties";
using Message = std::unique_ptr<sd_bus_message, decltype(&sd_bus_message_unref)>;

Fd deviceFd(int fd, dev_t device)
{
    Fd copy(fcntl(fd, F_DUPFD_CLOEXEC, 0));
    struct stat info{};
    if (!copy || fstat(copy.get(), &info) < 0 || !S_ISCHR(info.st_mode) || info.st_rdev != device) {
        return Fd();
    }
    const int flags = fcntl(copy.get(), F_GETFL);
    if (flags < 0 || fcntl(copy.get(), F_SETFL, flags | O_NONBLOCK) < 0) {
        return Fd();
    }
    return copy;
}
}

Fd::~Fd()
{
    if (m_fd >= 0) {
        close(m_fd);
    }
}

Fd::Fd(Fd &&from) noexcept : m_fd(from.release()) {}

Fd &Fd::operator=(Fd &&from) noexcept
{
    Fd old(std::exchange(m_fd, from.release()));
    return *this;
}

int Fd::release()
{
    return std::exchange(m_fd, -1);
}

Session::~Session()
{
    close();
}

void Session::close()
{
    stopWatching();
    if (std::exchange(m_control, false)) {
        sd_bus_call_method(m_bus, service, m_path.c_str(), session, "ReleaseControl", nullptr, nullptr, "");
    }
    m_bus = sd_bus_unref(m_bus);
    m_changes.clear();
    m_active = false;
}

bool Session::open(Loop &loop, std::function<void(bool)> active,
                   std::function<void(dev_t, DevicePause)> paused, std::function<void(dev_t, Fd)> resumed,
                   std::function<void()> failed)
{
    auto fail = [](const char *reason, int error) {
        std::fprintf(stderr, "KEngine DRM: %s%s%s\n", reason, error < 0 ? ": " : "", error < 0 ? std::strerror(-error) : "");
        return false;
    };

    int result = sd_bus_open_system(&m_bus);
    if (result < 0) {
        return fail("cannot reach logind to find a login session", result);
    }
    sd_bus_set_method_call_timeout(m_bus, 2000000);
    const char *id = std::getenv("XDG_SESSION_ID");
    sd_bus_message *reply = nullptr;
    constexpr char managerPath[] = "/org/freedesktop/login1";
    if (id && *id) {
        result = sd_bus_call_method(m_bus, service, managerPath, manager, "GetSession", nullptr, &reply, "s", id);
    }
    if (result < 0 || !reply) {
        result = sd_bus_call_method(m_bus, service, managerPath, manager, "GetSessionByPID", nullptr, &reply,
                                    "u", static_cast<uint32_t>(getpid()));
    }
    Message lookup(reply, sd_bus_message_unref);
    const char *path = nullptr;
    if (result < 0 || sd_bus_message_read(lookup.get(), "o", &path) <= 0) {
        return fail("no logind login session for this process", result);
    }
    m_path = path;

    reply = nullptr;
    result = sd_bus_get_property(m_bus, service, path, session, "Seat", nullptr, &reply, "(so)");
    Message seatReply(reply, sd_bus_message_unref);
    const char *name = nullptr;
    const char *seatPath = nullptr;
    if (result < 0 || sd_bus_message_read(seatReply.get(), "(so)", &name, &seatPath) <= 0 || !*name) {
        return fail("the logind session has no seat", result);
    }
    m_seat = name;
    m_seatPath = seatPath;

    for (const auto *member : {"PauseDevice", "ResumeDevice", "PropertiesChanged"}) {
        result = sd_bus_match_signal(m_bus, nullptr, service, path,
                                     std::strcmp(member, "PropertiesChanged") == 0 ? properties : session,
                                     member, &Session::signal, this);
        if (result < 0) {
            return fail("cannot watch logind session", result);
        }
    }

    result = sd_bus_call_method(m_bus, service, path, session, "TakeControl", nullptr, nullptr, "b", 0);
    if (result < 0) {
        return fail("logind refused session control", result);
    }
    m_control = true;
    if (!readActive()) {
        return fail("cannot read logind session activity", 0);
    }
    if (!m_active) {
        result = sd_bus_call_method(m_bus, service, path, session, "Activate", nullptr, nullptr, "");
        if (result < 0 || !readActive()) {
            return fail("could not activate the logind session", result);
        }
        const auto deadline = monotonicNow() + 1000000000;
        while (!m_active) {
            const auto remaining = deadline - monotonicNow();
            if (remaining <= 0) {
                return fail("the logind session is inactive", 0);
            }
            result = sd_bus_process(m_bus, nullptr);
            if (result == 0) {
                result = sd_bus_wait(m_bus, remaining / 1000);
            }
            if (result < 0) {
                return fail("could not activate the logind session", result);
            }
            if (!m_changes.empty()) {
                m_changes.clear();
                if (!readActive()) {
                    return fail("cannot read logind session activity", 0);
                }
            }
        }
    }

    m_onActive = std::move(active);
    m_onPause = std::move(paused);
    m_onResume = std::move(resumed);
    m_onFailure = std::move(failed);
    m_fd = sd_bus_get_fd(m_bus);
    if (m_fd < 0 || !loop.watch(m_fd, EPOLLIN, [this](uint32_t events) {
            if (events & (EPOLLERR | EPOLLHUP)) {
                reportFailure();
            } else {
                dispatch();
            }
        })) {
        return fail("cannot poll logind", m_fd);
    }
    m_loop = &loop;
    m_timer = loop.at(monotonicNow(), [this] {
        m_timer = 0;
        dispatch();
    });
    return true;
}

void Session::stopWatching()
{
    if (m_loop) {
        m_loop->forget(m_fd);
        m_loop->cancel(m_timer);
        m_loop = nullptr;
    }
}

bool Session::readActive()
{
    int active = 0;
    if (sd_bus_get_property_trivial(m_bus, service, m_path.c_str(), session, "Active",
                                    nullptr, 'b', &active) < 0) {
        return false;
    }
    m_active = active != 0;
    return true;
}

Fd Session::take(dev_t device, bool &paused)
{
    sd_bus_message *reply = nullptr;
    const int result = sd_bus_call_method(m_bus, service, m_path.c_str(), session, "TakeDevice",
                                          nullptr, &reply, "uu", major(device), minor(device));
    Message message(reply, sd_bus_message_unref);
    int fd = -1;
    int inactive = 0;
    if (result < 0) {
        return Fd();
    }
    if (sd_bus_message_read(message.get(), "hb", &fd, &inactive) <= 0) {
        release(device);
        return Fd();
    }
    paused = inactive != 0;
    auto copy = deviceFd(fd, device);
    if (!copy) {
        release(device);
    }
    return copy;
}

void Session::release(dev_t device)
{
    if (m_acknowledging == device) {
        m_releaseAfterAck = true;
        return;
    }
    ++m_leaving[device];
    send("ReleaseDevice", m_path.c_str(), session, "uu", major(device), minor(device));
}

void Session::switchTo(unsigned console)
{
    send("SwitchTo", m_seatPath.c_str(), seatInterface, "u", console);
}

void Session::send(const char *method, const char *path, const char *interface, const char *types,
                   unsigned first, unsigned second)
{
    sd_bus_message *message = nullptr;
    const int result = sd_bus_message_new_method_call(m_bus, &message, service, path, interface, method);
    Message call(message, sd_bus_message_unref);
    if (result < 0 || sd_bus_message_set_expect_reply(call.get(), 0) < 0) {
        return;
    }
    int appended = 0;
    if (types[0] && types[1]) {
        appended = sd_bus_message_append(call.get(), types, first, second);
    } else if (types[0]) {
        appended = sd_bus_message_append(call.get(), types, first);
    }
    if (appended >= 0 && sd_bus_send(m_bus, call.get(), nullptr) >= 0 && m_loop) {
        m_loop->change(m_fd, EPOLLIN | EPOLLOUT);
    }
}

int Session::signal(sd_bus_message *message, void *data, sd_bus_error *)
{
    auto &self = *static_cast<Session *>(data);
    if (sd_bus_message_is_signal(message, session, "PauseDevice") > 0) {
        unsigned majorNumber = 0;
        unsigned minorNumber = 0;
        const char *kind = nullptr;
        if (sd_bus_message_read(message, "uus", &majorNumber, &minorNumber, &kind) > 0) {
            const auto pause = std::strcmp(kind, "pause") == 0 ? DevicePause::Requested :
                std::strcmp(kind, "gone") == 0 ? DevicePause::Gone : DevicePause::Forced;
            const dev_t device = makedev(majorNumber, minorNumber);
            if (const auto left = self.m_leaving.find(device); pause == DevicePause::Gone && left != self.m_leaving.end()) {
                if (--left->second == 0) {
                    self.m_leaving.erase(left);
                }
                return 0;
            }
            self.m_changes.push_back({Change::Pause, device, false, Fd(), pause});
        }
    } else if (sd_bus_message_is_signal(message, session, "ResumeDevice") > 0) {
        unsigned majorNumber = 0;
        unsigned minorNumber = 0;
        int fd = -1;
        if (sd_bus_message_read(message, "uuh", &majorNumber, &minorNumber, &fd) > 0) {
            const dev_t device = makedev(majorNumber, minorNumber);
            self.m_changes.push_back({Change::Resume, device, false, deviceFd(fd, device)});
        }
    } else {
        const char *interface = nullptr;
        if (sd_bus_message_read(message, "s", &interface) <= 0 || std::strcmp(interface, session) != 0 ||
            sd_bus_message_enter_container(message, 'a', "{sv}") <= 0) {
            return 0;
        }
        int result = 0;
        while ((result = sd_bus_message_enter_container(message, 'e', "sv")) > 0) {
            const char *name = nullptr;
            if (sd_bus_message_read(message, "s", &name) <= 0) {
                return 0;
            }
            if (std::strcmp(name, "Active") == 0) {
                int active = 0;
                if (sd_bus_message_read(message, "v", "b", &active) > 0) {
                    self.m_changes.push_back({Change::Active, 0, active != 0, Fd()});
                }
                return 0;
            }
            if (sd_bus_message_skip(message, "v") < 0 || sd_bus_message_exit_container(message) < 0) {
                return 0;
            }
        }
        if (result == 0 && sd_bus_message_exit_container(message) >= 0 &&
            sd_bus_message_enter_container(message, 'a', "s") > 0) {
            const char *name = nullptr;
            while (sd_bus_message_read(message, "s", &name) > 0) {
                if (std::strcmp(name, "Active") == 0) {
                    self.m_changes.push_back({Change::ReadActive, 0, false, Fd()});
                    break;
                }
            }
        }
    }
    return 0;
}

void Session::dispatch()
{
    m_loop->cancel(std::exchange(m_timer, 0));
    for (unsigned i = 0; i < 64; ++i) {
        const int result = sd_bus_process(m_bus, nullptr);
        if (result < 0) {
            reportFailure();
            return;
        }
        for (auto &change : std::exchange(m_changes, {})) {
            const bool wasActive = m_active;
            switch (change.kind) {
            case Change::Active:
                m_active = change.flag;
                break;
            case Change::ReadActive:
                if (!readActive()) {
                    reportFailure();
                    return;
                }
                break;
            case Change::Pause:
                if (change.pause == DevicePause::Requested) {
                    m_acknowledging = change.device;
                }
                m_onPause(change.device, change.pause);
                if (m_acknowledging) {
                    m_acknowledging.reset();
                    send("PauseDeviceComplete", m_path.c_str(), session, "uu", major(change.device), minor(change.device));
                    if (std::exchange(m_releaseAfterAck, false)) {
                        release(change.device);
                    }
                }
                break;
            case Change::Resume:
                m_onResume(change.device, std::move(change.fd));
                break;
            }
            if (wasActive != m_active) {
                m_onActive(m_active);
            }
        }
        if (result == 0) {
            updateWatch();
            return;
        }
    }
    m_timer = m_loop->at(monotonicNow(), [this] {
        m_timer = 0;
        dispatch();
    });
}

void Session::updateWatch()
{
    const int events = sd_bus_get_events(m_bus);
    uint64_t deadline = UINT64_MAX;
    if (events < 0 || sd_bus_get_timeout(m_bus, &deadline) < 0) {
        reportFailure();
        return;
    }
    m_loop->change(m_fd, ((events & POLLIN) ? EPOLLIN : 0u) | ((events & POLLOUT) ? EPOLLOUT : 0u));
    m_loop->cancel(m_timer);
    m_timer = 0;
    if (deadline < uint64_t{std::numeric_limits<Nanoseconds>::max()} / 1000) {
        m_timer = m_loop->at(static_cast<Nanoseconds>(deadline * 1000), [this] {
            m_timer = 0;
            dispatch();
        });
    }
}

void Session::reportFailure()
{
    stopWatching();
    std::fprintf(stderr, "KEngine DRM: lost the logind connection\n");
    m_onFailure();
}
}
