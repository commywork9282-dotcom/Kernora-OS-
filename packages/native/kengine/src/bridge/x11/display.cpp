// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "display.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <span>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace bridge::x11
{
namespace
{
constexpr char directory[] = "/tmp/.X11-unix";

bool same(const struct stat &one, const struct stat &other)
{
    return one.st_dev == other.st_dev && one.st_ino == other.st_ino;
}

void removeOwned(const std::string &path, const struct stat &known)
{
    struct stat current {};
    if (known.st_ino && lstat(path.c_str(), &current) == 0 && same(known, current)) {
        unlink(path.c_str());
    }
}

bool writeAll(int fd, std::span<const char> bytes)
{
    while (!bytes.empty()) {
        const ssize_t written = write(fd, bytes.data(), bytes.size());
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return false;
        }
        bytes = bytes.subspan(static_cast<size_t>(written));
    }
    return true;
}

void reapLock(const std::string &path)
{
    kdp::UniqueFd fd(open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
    struct stat info {};
    char line[12]{};
    if (!fd || fstat(fd.get(), &info) < 0 || !S_ISREG(info.st_mode) || info.st_size != 11
        || read(fd.get(), line, sizeof(line)) != 11 || line[10] != '\n') {
        return;
    }
    const char *first = std::find_if(line, line + 10, [](char ch) { return ch != ' '; });
    pid_t pid = 0;
    const auto number = std::from_chars(first, line + 10, pid);
    if (number.ec == std::errc{} && number.ptr == line + 10 && pid > 0 && kill(pid, 0) < 0 && errno == ESRCH) {
        removeOwned(path, info);
    }
}

kdp::UniqueFd localSocket()
{
    return kdp::UniqueFd(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
}
}

Display::~Display()
{
    release();
}

void Display::release()
{
    for (auto &fd : sockets) {
        fd = {};
    }
    removeOwned(m_path, m_socketInfo);
    removeOwned(m_lock, m_lockInfo);
    if (!m_authority.empty()) {
        unlink(m_authority.c_str());
        m_authority.clear();
    }
    m_lockInfo = {};
    m_socketInfo = {};
}

bool Display::reserve()
{
    if (mkdir(directory, 01777) == 0 && chmod(directory, 01777) < 0) {
        return false;
    }
    struct stat info {};
    if (lstat(directory, &info) < 0 || !S_ISDIR(info.st_mode) || !(info.st_mode & S_ISVTX)
        || (info.st_uid != 0 && info.st_uid != geteuid())) {
        return false;
    }
    for (int number = 0; number < 256; ++number) {
        if (tryDisplay(number)) {
            m_number = number;
            return authorize();
        }
        release();
    }
    return false;
}

bool Display::tryDisplay(int number)
{
    const std::string suffix = std::to_string(number);
    m_lock = "/tmp/.X" + suffix + "-lock";
    m_path = std::string(directory) + "/X" + suffix;

    auto lock = kdp::UniqueFd(open(m_lock.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0444));
    if (!lock && errno == EEXIST) {
        reapLock(m_lock);
        lock = kdp::UniqueFd(open(m_lock.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0444));
    }
    if (!lock || fstat(lock.get(), &m_lockInfo) < 0) {
        return false;
    }
    char line[12];
    if (std::snprintf(line, sizeof(line), "%10ld\n", static_cast<long>(getpid())) != 11
        || !writeAll(lock.get(), std::span(line, 11))) {
        return false;
    }

    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path + 1, m_path.data(), m_path.size());
    const socklen_t length = offsetof(sockaddr_un, sun_path) + m_path.size() + 1;
    sockets[1] = localSocket();
    if (!sockets[1] || bind(sockets[1].get(), reinterpret_cast<sockaddr *>(&address), length) < 0 || listen(sockets[1].get(), 128) < 0) {
        return false;
    }

    std::memcpy(address.sun_path, m_path.c_str(), m_path.size() + 1);
    struct stat old {};
    if (lstat(m_path.c_str(), &old) == 0) {
        kdp::UniqueFd probe = localSocket();
        if (!S_ISSOCK(old.st_mode) || old.st_uid != geteuid() || !probe
            || connect(probe.get(), reinterpret_cast<sockaddr *>(&address), length) == 0 || errno != ECONNREFUSED) {
            return false;
        }
        removeOwned(m_path, old);
    }
    sockets[0] = localSocket();
    return sockets[0] && bind(sockets[0].get(), reinterpret_cast<sockaddr *>(&address), length) == 0
        && lstat(m_path.c_str(), &m_socketInfo) == 0 && listen(sockets[0].get(), 128) == 0;
}

bool Display::authorize()
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime || *runtime != '/') {
        return false;
    }
    std::string path = std::string(runtime) + "/kdp-xauth-XXXXXX";
    kdp::UniqueFd file(mkostemp(path.data(), O_CLOEXEC));
    if (!file) {
        return false;
    }
    m_authority = std::move(path);
    if (fchmod(file.get(), 0600) < 0) {
        return false;
    }
    std::array<char, 16> cookie;
    if (getrandom(cookie.data(), cookie.size(), 0) != static_cast<ssize_t>(cookie.size())) {
        return false;
    }
    std::vector<char> record{char(0xff), char(0xff)};
    const auto field = [&](std::string_view bytes) {
        record.push_back(0);
        record.push_back(static_cast<char>(bytes.size()));
        record.insert(record.end(), bytes.begin(), bytes.end());
    };
    field("");
    field(std::to_string(m_number));
    field("MIT-MAGIC-COOKIE-1");
    field({cookie.data(), cookie.size()});
    return writeAll(file.get(), record);
}
}
