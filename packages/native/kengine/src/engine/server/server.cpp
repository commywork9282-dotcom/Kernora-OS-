// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server.h"

#include "../loop.h"

#include <cstring>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr int mostDisplays = 32;
constexpr size_t mostClients = 512;

std::optional<uint32_t> ownProcess(int socket)
{
    ucred peer{};
    socklen_t length = sizeof(peer);
    if (getsockopt(socket, SOL_SOCKET, SO_PEERCRED, &peer, &length) < 0 || peer.uid != geteuid()) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(peer.pid);
}
}

Server::Server(Loop &loop, Desktop &desktop, const SeatInfo &seat)
    : m_loop(loop)
    , m_desktop(desktop)
    , m_clipboard([this](Clipboard::Kind kind) {
        for (const auto &[number, client] : m_clients) {
            if (client->watchesSelection() || m_desktop.focusedOwner() == client.get()) {
                client->showSelection(kind);
            }
        }
    })
    , m_idle(loop, desktop)
    , m_seat(seat)
{
}

Server::~Server()
{
    *m_self = nullptr;
    if (m_socket) {
        m_loop.forget(m_socket.get());
        unlink(m_path.c_str());
        unlink((m_path + ".lock").c_str());
    }
    while (!m_clients.empty()) {
        m_clients.erase(m_clients.begin());
    }
}

void Server::offerDmabufs(const DmaBufImporter &importer)
{
    if (!m_dmabuf) {
        m_dmabuf.emplace(importer);
    }
}

bool Server::listen(const std::string &directory)
{
    for (int number = 0; number < mostDisplays; ++number) {
        const std::string display = "kdp-" + std::to_string(number);
        if (listenAt(directory + '/' + display)) {
            m_display = display;
            return m_loop.watch(m_socket.get(), EPOLLIN, [this](uint32_t) {
                welcomeAll();
            });
        }
    }
    return false;
}

bool Server::listenAt(const std::string &path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof(address.sun_path)) {
        return false;
    }
    std::memcpy(address.sun_path, path.c_str(), path.size());

    kdp::UniqueFd lock(open((path + ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (!lock || flock(lock.get(), LOCK_EX | LOCK_NB) < 0) {
        return false;
    }
    if (unlink(path.c_str()) < 0 && errno != ENOENT) {
        return false;
    }
    kdp::UniqueFd socket(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (!socket || bind(socket.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) < 0) {
        return false;
    }
    if (chmod(path.c_str(), 0600) < 0 || ::listen(socket.get(), 64) < 0) {
        unlink(path.c_str());
        return false;
    }
    m_lock = std::move(lock);
    m_socket = std::move(socket);
    m_path = path;
    return true;
}

const std::string &Server::display() const
{
    return m_display;
}

void Server::welcomeAll()
{
    while (true) {
        kdp::UniqueFd socket(accept4(m_socket.get(), nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
        if (!socket) {
            return;
        }
        if (const std::optional<uint32_t> process = ownProcess(socket.get())) {
            adopt(std::move(socket), 0, *process);
        }
    }
}

bool Server::adopt(kdp::UniqueFd socket, uint32_t roles, uint32_t process)
{
    if (m_clients.size() >= mostClients) {
        return false;
    }
    const uint32_t number = ++m_lastClient;
    const DmaBufFeedback *dmabuf = m_dmabuf && m_dmabuf->table ? &*m_dmabuf : nullptr;
    auto client = std::make_unique<Client>(number, std::move(socket), roles, process, m_loop, m_desktop, m_clipboard, m_panels, m_idle, m_seat, dmabuf,
                                           [this](kdp::UniqueFd given, uint32_t given_roles, uint32_t user) {
                                               return adopt(std::move(given), given_roles, user);
                                           });
    if (!client->start([this] {
            planSweep();
        })) {
        return false;
    }
    m_clients.emplace(number, std::move(client));
    if (roles & Client::greeterRole) {
        m_desktop.setGreeter(number);
    }
    return true;
}

void Server::planSweep()
{
    if (std::exchange(m_sweepPlanned, true)) {
        return;
    }
    m_loop.later([self = m_self] {
        Server *server = *self;
        if (!server) {
            return;
        }
        server->m_sweepPlanned = false;
        for (auto at = server->m_clients.begin(); at != server->m_clients.end();) {
            if (at->second->dead()) {
                const std::unique_ptr<Client> client = std::move(at->second);
                at = server->m_clients.erase(at);
            } else {
                ++at;
            }
        }
    });
}

size_t Server::clients() const
{
    return m_clients.size();
}

Panels &Server::panels()
{
    return m_panels;
}

void Server::showOutput(const Screen &screen)
{
    for (const auto &[number, client] : m_clients) {
        client->showOutput(screen);
    }
}

void Server::hideOutput(uint32_t name, Nanoseconds time)
{
    for (const auto &[number, client] : m_clients) {
        client->framePresented(name, time, 0);
        client->hideOutput(name);
    }
}

bool Server::frameAwaited(uint32_t output) const
{
    return std::ranges::any_of(m_clients, [output](const auto &entry) {
        return entry.second->frameAwaited(output);
    });
}

void Server::frameDrawn(uint32_t output, Nanoseconds time)
{
    for (const auto &[number, client] : m_clients) {
        client->frameDrawn(output, time);
    }
}

void Server::framePresented(uint32_t output, Nanoseconds time, uint32_t refresh)
{
    for (const auto &[number, client] : m_clients) {
        client->framePresented(output, time, refresh);
    }
}

void Server::animationsFinished(const std::vector<Finished> &finished)
{
    for (const Finished &animation : finished) {
        const auto at = m_clients.find(static_cast<uint32_t>(animation.layer >> 32));
        if (at != m_clients.end()) {
            at->second->animationFinished(animation);
        }
    }
}

void Server::keyboardChanged()
{
    for (auto &[number, client] : m_clients) {
        client->keyboardChanged();
    }
}

void Server::layoutsChanged()
{
    for (const auto &[number, client] : m_clients) {
        client->layoutsChanged();
    }
}

void Server::seatChanged()
{
    for (const auto &[number, client] : m_clients) {
        client->seatChanged();
    }
}
}
