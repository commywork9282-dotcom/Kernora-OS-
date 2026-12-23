// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "wire.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct wl_display;

namespace bridge
{
class Bridge;

class Sandboxes
{
public:
    static constexpr std::string_view name = "wp_security_context_manager_v1";

    explicit Sandboxes(Bridge &bridge);
    ~Sandboxes();
    void announce(wl_display *display);
    void open(kdp::UniqueFd listening, kdp::UniqueFd closing, const std::string &application);
    void clear();

private:
    class Socket;

    Bridge &m_bridge;
    std::vector<std::unique_ptr<Socket>> m_sockets;
};
}
