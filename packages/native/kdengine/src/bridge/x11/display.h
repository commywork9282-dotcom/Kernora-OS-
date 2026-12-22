// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <array>
#include <string>
#include <sys/stat.h>

namespace bridge::x11
{
class Display
{
public:
    ~Display();
    bool reserve();
    int number() const { return m_number; }
    std::string name() const { return ":" + std::to_string(m_number); }
    const std::string &authority() const { return m_authority; }
    std::array<kdp::UniqueFd, 2> sockets;

private:
    bool tryDisplay(int number);
    bool authorize();
    void release();

    int m_number = -1;
    std::string m_lock;
    std::string m_path;
    std::string m_authority;
    struct stat m_lockInfo {};
    struct stat m_socketInfo {};
};
}
