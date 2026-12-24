// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"
#include "dmabuf_image.h"
#include "panels.h"
#include "idle.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kengine
{
class Server
{
public:
    Server(Loop &loop, Desktop &desktop, const SeatInfo &seat);
    ~Server();
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    void offerDmabufs(const DmaBufImporter &importer);
    bool listen(const std::string &directory);
    const std::string &display() const;
    bool adopt(kdp::UniqueFd socket, uint32_t roles, uint32_t process = 0);
    size_t clients() const;

    Panels &panels();
    Idle &idle() { return m_idle; }
    void showOutput(const Screen &screen);
    void hideOutput(uint32_t name, Nanoseconds time);
    bool frameAwaited(uint32_t output) const;
    void frameDrawn(uint32_t output, Nanoseconds time);
    void framePresented(uint32_t output, Nanoseconds time, uint32_t refresh);
    void animationsFinished(const std::vector<Finished> &finished);
    void seatChanged();
    void layoutsChanged();
    void keyboardChanged();

private:
    bool listenAt(const std::string &path);
    void welcomeAll();
    void planSweep();

    Loop &m_loop;
    Desktop &m_desktop;
    Clipboard m_clipboard;
    Panels m_panels;
    Idle m_idle;
    const SeatInfo &m_seat;
    kdp::UniqueFd m_lock;
    kdp::UniqueFd m_socket;
    std::string m_path;
    std::string m_display;
    std::optional<DmaBufFeedback> m_dmabuf;
    uint32_t m_lastClient = 0;
    std::map<uint32_t, std::unique_ptr<Client>> m_clients;
    std::shared_ptr<Server *> m_self = std::make_shared<Server *>(this);
    bool m_sweepPlanned = false;
};
}
