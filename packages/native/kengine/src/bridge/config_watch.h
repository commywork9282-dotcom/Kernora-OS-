// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>
#include <functional>
#include <map>
#include <string>
#include <wayland-server-core.h>

namespace bridge
{
class ConfigWatch
{
public:
    ConfigWatch(wl_event_loop *loop, std::string file, std::function<void()> changed);
    ~ConfigWatch();
    ConfigWatch(const ConfigWatch &) = delete;
    ConfigWatch &operator=(const ConfigWatch &) = delete;

private:
    void open();
    void read();

    wl_event_loop *m_loop;
    std::string m_file;
    std::function<void()> m_changed;
    wl_event_source *m_source = nullptr;
    kdp::UniqueFd m_watch;
    std::map<int, std::map<std::string, bool>> m_names;
};
}
