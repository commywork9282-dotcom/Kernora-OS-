// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>

#include <memory>
#include <string_view>
#include <vector>

struct wl_client;
struct wl_display;
struct wl_event_loop;
struct wl_resource;

namespace bridge
{
class PipeWire;
class Screens;
class Windows;

class Screencast final
{
public:
    static constexpr std::string_view name = "zkde_screencast_unstable_v1";

    Screencast(wl_display *display, kdp::Display &engine, const Windows &windows, const Screens &screens);
    ~Screencast();
    Screencast(const Screencast &) = delete;
    Screencast &operator=(const Screencast &) = delete;

    void screensChanged();

private:
    class Cast;
    struct Calls;

    std::shared_ptr<PipeWire> server();

    wl_event_loop *m_loop;
    kdp::Display &m_engine;
    const Windows &m_windows;
    const Screens &m_screens;
    uint32_t m_camera;
    std::shared_ptr<PipeWire> m_server;
    std::vector<Cast *> m_casts;
};
}
