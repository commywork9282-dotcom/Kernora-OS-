// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <client.h>

#include <chrono>
#include <string>

namespace bridge
{
kdp::UniqueFd inherited(const char *variable);

class Door {
public:
    Door() = default;
    Door(const Door &) = delete;
    Door &operator=(const Door &) = delete;
    ~Door();

    bool open();
    bool offer() const;
    bool take();
    void shut();
    void awaitShut(std::chrono::milliseconds longest) const;

    explicit operator bool() const;
    const std::string &name() const;
    kdp::UniqueFd socket() const;

private:
    bool open(const std::string &directory, const std::string &name);

    kdp::UniqueFd m_socket;
    kdp::UniqueFd m_lock;
    std::string m_name;
    std::string m_path;
};
}
