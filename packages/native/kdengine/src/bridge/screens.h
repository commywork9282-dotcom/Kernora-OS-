// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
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
    Output(wl_display *display, const Screen &screen);
    ~Output();
    wl_global *retire();
    void set(const Screen &screen);
    void describeClient(wl_client *client) const;
    const Screen &screen() const;
    std::string title() const;
    wl_resource *seenBy(wl_client *client) const;
    const std::vector<wl_resource *> &resources() const;
    void describe(wl_resource *resource) const;
    void describeLogical(wl_resource *resource) const;
    void addLogical(wl_resource *resource);
    void forget(wl_resource *resource);

private:
    static void bind(wl_client *client, void *data, uint32_t version, uint32_t id);

    Screen m_screen;
    wl_global *m_global;
    std::vector<wl_resource *> m_resources;
    std::vector<wl_resource *> m_logical;
};

class Screens
{
public:
    explicit Screens(wl_display *display);
    ~Screens();
    void set(const Screen &screen);
    void remove(uint32_t name);
    void clear();
    const Output *main() const;
    const std::vector<std::unique_ptr<Output>> &outputs() const;
    float scale() const;
    void sendSyncOutput(wl_client *client, wl_resource *feedback) const;
    void sendEnter(wl_resource *surface) const;

private:
    struct Retired;
    void sendLeave(const Output &output) const;

    wl_display *m_display;
    wl_global *m_logical;
    std::vector<std::unique_ptr<Output>> m_outputs;
    std::vector<std::unique_ptr<Retired>> m_retired;
};
}
