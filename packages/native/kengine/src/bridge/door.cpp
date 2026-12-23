// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "door.h"

#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr char socketVariable[] = "KDP_WAYLAND_SOCKET";
constexpr char nameVariable[] = "KDP_WAYLAND_NAME";
constexpr int places = 32;

std::string runtimeDirectory()
{
    const char *directory = getenv("XDG_RUNTIME_DIR");
    return directory && *directory == '/' ? directory : "";
}

bool listens(int socket)
{
    int answer = 0;
    socklen_t size = sizeof(answer);
    return getsockopt(socket, SOL_SOCKET, SO_ACCEPTCONN, &answer, &size) == 0 && answer;
}
}

kdp::UniqueFd inherited(const char *variable)
{
    const char *number = getenv(variable);
    int fd = -1;
    if (number) {
        const char *end = number + std::strlen(number);
        const auto [rest, error] = std::from_chars(number, end, fd);
        if (error != std::errc{} || rest != end || fd <= STDERR_FILENO || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
            fd = -1;
        }
    }
    unsetenv(variable);
    return kdp::UniqueFd(fd);
}

Door::~Door()
{
    if (m_lock) {
        shut();
    }
}

bool Door::open()
{
    const std::string directory = runtimeDirectory();
    if (directory.empty()) {
        return false;
    }
    for (int place = 0; place <= places; ++place) {
        if (open(directory, "wayland-" + std::to_string(place))) {
            return true;
        }
    }
    return false;
}

bool Door::open(const std::string &directory, const std::string &name)
{
    const std::string path = directory + "/" + name;
    sockaddr_un address{};
    if (path.size() >= sizeof(address.sun_path)) {
        return false;
    }
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

    kdp::UniqueFd lock(::open((path + ".lock").c_str(), O_CREAT | O_CLOEXEC | O_RDWR | O_NOFOLLOW, 0660));
    if (!lock || flock(lock.get(), LOCK_EX | LOCK_NB) < 0) {
        return false;
    }
    if (unlink(path.c_str()) < 0 && errno != ENOENT) {
        return false;
    }
    kdp::UniqueFd socket(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    if (!socket || bind(socket.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) < 0 || listen(socket.get(), 128) < 0) {
        return false;
    }
    m_socket = std::move(socket);
    m_lock = std::move(lock);
    m_name = name;
    m_path = path;
    return true;
}

bool Door::offer() const
{
    return fcntl(m_socket.get(), F_SETFD, 0) == 0 && setenv(socketVariable, std::to_string(m_socket.get()).c_str(), 1) == 0
        && setenv(nameVariable, m_name.c_str(), 1) == 0;
}

bool Door::take()
{
    kdp::UniqueFd socket = inherited(socketVariable);
    const char *name = getenv(nameVariable);
    const std::string directory = runtimeDirectory();
    if (socket && listens(socket.get()) && name && *name && !directory.empty()) {
        m_socket = std::move(socket);
        m_name = name;
        m_path = directory + "/" + m_name;
    }
    unsetenv(nameVariable);
    return static_cast<bool>(m_socket);
}

void Door::shut()
{
    if (!m_socket) {
        return;
    }
    unlink(m_path.c_str());
    if (m_lock) {
        unlink((m_path + ".lock").c_str());
    }
    shutdown(m_socket.get(), SHUT_RDWR);
    m_socket = {};
    m_lock = {};
}

void Door::awaitShut(std::chrono::milliseconds longest) const
{
    pollfd watch{m_socket.get(), 0, 0};
    poll(&watch, 1, static_cast<int>(longest.count()));
}

Door::operator bool() const
{
    return static_cast<bool>(m_socket);
}

const std::string &Door::name() const
{
    return m_name;
}

kdp::UniqueFd Door::socket() const
{
    return kdp::UniqueFd(fcntl(m_socket.get(), F_DUPFD_CLOEXEC, 3));
}
}
