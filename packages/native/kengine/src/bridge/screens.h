// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "retired.h"

#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
struct Monitor {
    std::string connector;
    std::string maker;
    std::string model;
    int32_t millimetresWide = 0;
    int32_t millimetresHigh = 0;
    uint32_t rank = 0;
    uint32_t turn = 0;
};

struct Whereabouts {
    uint32_t home = 0;
    uint32_t main = 0;
    std::vector<uint32_t> all;
    static Whereabouts of(uint32_t home, uint32_t main, std::span<const std::byte> all);
    bool on(uint32_t screen) const;
};

struct Screen {
    uint32_t name = 0;
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    float scale = 1;
    uint32_t refresh = 0;
};

class Output
{
public:
    Output(wl_display *display, const Screen &screen, const Monitor &monitor);
    ~Output();
    wl_global *retire();
    void set(const Screen &screen, const Monitor &monitor);
    void describeClient(wl_client *client) const;
    const Screen &screen() const;
    const Monitor &monitor() const;
    std::string title() const;
    std::string description() const;
    wl_resource *seenBy(wl_client *client) const;
    const std::vector<wl_resource *> &resources() const;
    void describe(wl_resource *resource, bool first) const;
    void describeLogical(wl_resource *resource, bool first) const;
    void addLogical(wl_resource *resource);
    void forget(wl_resource *resource);

private:
    static void bind(wl_client *client, void *data, uint32_t version, uint32_t id);

    Screen m_screen;
    Monitor m_monitor;
    wl_global *m_global;
    std::vector<wl_resource *> m_resources;
    std::vector<wl_resource *> m_logical;
};

class Screens
{
public:
    explicit Screens(wl_display *display);
    ~Screens();
    void describe(uint32_t name, Monitor monitor);
    void turn(uint32_t name, uint32_t turn);
    void set(const Screen &screen);
    void remove(uint32_t name);
    void clear();
    const Output *main() const;
    const Output *find(uint32_t name) const;
    const std::vector<std::unique_ptr<Output>> &outputs() const;
    float scale() const;
    uint32_t turn(uint32_t name) const;
    void sendSyncOutput(wl_client *client, wl_resource *feedback, uint32_t name) const;
    void sendEnter(wl_resource *surface, uint32_t name) const;
    void sendLeave(wl_resource *surface, uint32_t name) const;

private:
    void each(wl_resource *surface, uint32_t name, void (*send)(wl_resource *, wl_resource *)) const;

    wl_display *m_display;
    wl_global *m_logical;
    std::map<uint32_t, Monitor> m_monitors;
    std::vector<std::unique_ptr<Output>> m_outputs;
    Retired m_retired;
};
}
