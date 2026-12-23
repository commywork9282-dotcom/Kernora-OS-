// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>

#include <map>
#include <string>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
class Spaces
{
public:
    explicit Spaces(wl_display *display);
    const std::string &current() const { return m_current; }
    std::string_view idAt(uint32_t position) const;
    int32_t positionOf(std::string_view id) const;
    void stage(std::string_view id, std::string_view name);
    void commit(uint32_t rows, std::string_view current);
    void activate(std::string_view current);
    void attach(kdp::Display &engine, uint32_t desk);
    void request(kdp::DesktopAction action, uint32_t window, std::string_view id = {}, uint32_t position = 0, std::string_view name = {});
    void describe(wl_resource *manager);
    void give(wl_resource *manager, uint32_t object, std::string_view id);

private:
    struct Desktop {
        std::string id;
        std::string name;
    };

    std::string m_current;
    uint32_t m_rows = 2;
    std::vector<Desktop> m_desktops;
    std::vector<Desktop> m_staged;
    std::vector<wl_resource *> m_managers;
    std::map<wl_resource *, std::string> m_objects;
    kdp::Display *m_engine = nullptr;
    uint32_t m_desk = 0;
};
}
