// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "launches.h"
#include "programs.h"
#include "resource.h"
#include "spaces.h"

#include <client.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bridge
{
class BlurManager;
class ContrastManager;

class Windows final : private kdp::DeskEvents
{
public:
    static constexpr std::string_view name = "org_kde_plasma_window_management";

    Windows(wl_display *display, kdp::Display &engine, Programs &programs, Spaces &spaces, BlurManager &blur, ContrastManager &contrast);
    ~Windows() override;

    static std::string label(uint32_t window);

    void introduce(wl_resource *manager);
    void leave(wl_resource *manager);
    void showDesktop(bool on);
    void giveWindow(wl_resource *manager, uint32_t id, uint32_t window);
    void giveStack(wl_resource *manager, uint32_t id) const;
    uint32_t find(std::string_view label) const;
    std::string application(uint32_t window) const;
    bool anyVisible(uint32_t except) const;

    class Row;

private:
    struct Entry {
        uint32_t process = 0;
        uint32_t level = 0;
        uint32_t hints = 0;
        uint32_t states = 0;
        uint32_t parent = 0;
        std::string title;
        std::string app;
        std::string icon;
        std::string explicitIcon;
        std::string program;
        int32_t x = 0;
        int32_t y = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        std::vector<std::string> desktops;
        bool desktopsKnown = false;
        bool placed = false;
        bool told = false;
        std::vector<wl_resource *> rows;
        uint32_t flags() const;
        bool shown() const;
    };

    void tell(uint32_t window, Entry &entry);
    void sendStack(wl_resource *manager) const;
    template<typename Send>
    void each(uint32_t window, Send send);

    void opened(uint32_t window, uint32_t process, uint32_t level, uint32_t hints) override;
    void title(uint32_t window, std::string_view title) override;
    void app(uint32_t window, std::string_view app) override;
    void parent(uint32_t window, uint32_t parent) override;
    void states(uint32_t window, uint32_t states) override;
    void place(uint32_t window, float x, float y, float width, float height) override;
    void closed(uint32_t window) override;
    void stack(std::span<const std::byte> windows) override;
    void shortcut(uint32_t, uint32_t) override {}
    void pressed(uint32_t) override {}
    void turned(float, int32_t) override {}
    void picked(uint32_t, float, float) override {}
    void menu_wanted(uint32_t, float, float) override {}
    void pointed(float, float) override {}
    void desktop_info(std::string_view id, std::string_view name) override;
    void desktops_done(uint32_t rows, std::string_view current) override;
    void current_desktop(std::string_view current) override;
    void window_desktops(uint32_t window, std::string_view desktops) override;
    void desktop_action(uint32_t, uint32_t, std::string_view, uint32_t, std::string_view) override {}
    void opacity(uint32_t, float) override {}
    void blurring(uint32_t on) override;
    void desktop_shown(uint32_t on) override;
    void launching(std::string_view app) override;
    void room(uint32_t output, float x, float y, float width, float height) override;
    void outline(uint32_t window, float x, float y, float width, float height) override;
    void icon(uint32_t window, std::string_view name) override;
    void icon_picture(uint32_t window, kdp::UniqueFd memory, uint32_t width, uint32_t height) override;
    void colours(uint32_t, std::string_view) override {}
    void screen_edge(uint32_t, uint32_t) override {}
    void tile(uint32_t, uint32_t) override {}
    void tile_pulled(uint32_t, uint32_t, float, float) override {}

    kdp::Display &m_engine;
    Programs &m_programs;
    Spaces &m_spaces;
    wl_display *m_wayland;
    BlurManager &m_blur;
    ContrastManager &m_contrast;
    uint32_t m_desk;
    std::map<uint32_t, Entry> m_entries;
    std::vector<uint32_t> m_stack;
    std::vector<wl_resource *> m_managers;
    Launches m_launches;
    bool m_desktop = false;
};
}
