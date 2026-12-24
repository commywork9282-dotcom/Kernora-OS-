// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ipc.h"

#include <KScreenLocker/ksldapp.h>
#include <KWindowSystem>
#include <QGuiApplication>
#include <QSocketNotifier>

#include <charconv>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <string_view>
#include <unistd.h>
#include <utility>

namespace
{
constexpr int unavailable = 69;

class Locker final : public QObject
{
public:
    explicit Locker(kdp::UniqueFd socket)
        : m_socket(std::move(socket))
        , m_reader(m_socket.get(), QSocketNotifier::Read)
        , m_locker(*ScreenLocker::KSldApp::self())
    {
        connect(&m_reader, &QSocketNotifier::activated, this, [this] {
            handle(session_lock::receive(m_socket.get()).type);
        });
        connect(&m_locker, &ScreenLocker::KSldApp::aboutToLock, this, [this] {
            m_held = true;
            if (!m_state) {
                send('+');
            }
        });
        connect(&m_locker, &ScreenLocker::KSldApp::aboutToStartGreeter, this, [this] {
            prepareGreeter();
        });
        connect(&m_locker, &ScreenLocker::KSldApp::unlocked, this, [this] {
            if (std::exchange(m_held, false)) {
                send('-');
            }
        });
        m_locker.initialize();
    }

private:
    void send(char type)
    {
        if (!session_lock::send(m_socket.get(), type)) {
            _exit(unavailable);
        }
    }

    void handle(char type)
    {
        if (type < '0' || type > '2') {
            _exit(unavailable);
        }
        m_state = type - '0';
        if (m_state && m_locker.lockState() == ScreenLocker::KSldApp::Unlocked) {
            m_locker.lock(ScreenLocker::EstablishLock::Immediate);
        }
        if (m_state == 2) {
            m_locker.lockScreenShown();
        }
    }

    void prepareGreeter()
    {
        send('g');
        for (;;) {
            pollfd waiting{m_socket.get(), POLLIN, 0};
            if (poll(&waiting, 1, 5000) <= 0) {
                _exit(unavailable);
            }
            auto message = session_lock::receive(m_socket.get());
            if (message.type == 'g' && message.descriptor) {
                if (fcntl(message.descriptor.get(), F_SETFD, 0) < 0) {
                    _exit(unavailable);
                }
                m_locker.setWaylandFd(message.descriptor.release());
                if (m_state == 2) {
                    QMetaObject::invokeMethod(this, [this] { m_locker.lockScreenShown(); }, Qt::QueuedConnection);
                }
                return;
            }
            if (message.type < '0' || message.type > '2') {
                _exit(unavailable);
            }
            m_state = message.type - '0';
        }
    }

    kdp::UniqueFd m_socket;
    QSocketNotifier m_reader;
    ScreenLocker::KSldApp &m_locker;
    int m_state = 0;
    bool m_held = false;
};
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        return unavailable;
    }
    const std::string_view number(argv[1]);
    int fd = -1;
    const auto result = std::from_chars(number.data(), number.data() + number.size(), fd);
    if (result.ec != std::errc{} || result.ptr != number.data() + number.size() || fd < 3 || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
        return unavailable;
    }
    qputenv("QT_QPA_PLATFORM", "wayland");
    QGuiApplication application(argc, argv);
    if (!KWindowSystem::isPlatformWayland()) {
        return unavailable;
    }
    const Locker locker{kdp::UniqueFd(fd)};
    return application.exec();
}
