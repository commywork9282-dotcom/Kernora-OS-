// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"
#include "surface.h"

#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace bridge
{
class Shell : public Linked<Shell>
{
public:
    static void announce(wl_display *display);
    explicit Shell(wl_resource *resource);
    void destroy();
    void create_positioner(uint32_t id);
    void get_xdg_surface(uint32_t id, wl_resource *surface);
    void pong(uint32_t serial);
    static void hangPopup(wl_resource *popup, Surface &parent);
    wl_resource *resource() const;

    int surfaces = 0;

private:
    wl_resource *m_resource;
};

struct Wish {
    int32_t width = 0;
    int32_t height = 0;
    std::optional<Box> rect;
    uint32_t anchor = 0;
    uint32_t gravity = 0;
    uint32_t adjust = 0;
    int32_t offsetX = 0;
    int32_t offsetY = 0;
};

class Toplevel;
class Popup;

struct Pictures;
class Patience;
struct WindowIcon {
    std::string name;
    std::shared_ptr<const Pictures> pictures;
};

class ShellSurface final : public Role, public Linked<ShellSurface>, private kdp::WindowEvents
{
public:
    ShellSurface(wl_resource *resource, Shell &shell, Surface &surface);
    ~ShellSurface() override;

    void destroy();
    void get_toplevel(uint32_t id);
    void get_popup(uint32_t id, wl_resource *parent, wl_resource *positioner);
    void set_window_geometry(int32_t x, int32_t y, int32_t width, int32_t height);
    void ack_configure(uint32_t serial);

    bool mayCommit(bool content) override;
    void applied() override;
    bool waits() const override;
    bool hidden() const override;
    void surfaceGone() override;

    wl_resource *resource() const;
    Client &client() const;
    uint32_t window() const override;
    uint32_t number() const override;
    void framingChanged() override;
    std::optional<std::pair<float, float>> screenPosition() const override { return m_screenPosition; }
    void mannerChanged() override;
    void coloursChanged() override;
    void setModal(bool modal);
    void parentChanged();
    const std::string &token();
    Link<Surface> surface() const;
    wl_resource *toplevelResource() const;
    void setToplevel(Toplevel *toplevel);
    void setPopup(Popup *popup);
    void shut();
    void configureAgain();
    static ShellSurface *fromToplevel(wl_resource *resource);
    void stageIcon(std::shared_ptr<WindowIcon> icon);
    void postShellError(uint32_t code, const char *why) const;
    const std::optional<Box> &geometry() const { return m_geometry; }
    void ping(bool closing);
    void answered(uint32_t sign);

private:
    struct Order {
        uint32_t serial = 0;
        int32_t width = 0;
        int32_t height = 0;
    };

    void open();
    void pass();
    void send(uint32_t serial);
    void sendIcon();
    void sendColours();
    void configure(uint32_t serial, float width, float height, uint32_t states, float scale) override;
    void close() override;
    void kill() override;
    void placed(float x, float y) override;
    void screens(uint32_t home, uint32_t main, std::span<const std::byte> all) override;
    void place(float, float) override {}
    void borders(float, float, float, float) override {}
    void number(uint32_t window) override;
    void bounds(float width, float height) override;

    wl_resource *m_resource;
    Client &m_client;
    std::string m_token;
    Link<Shell> m_shell;
    Link<Surface> m_surface;
    Toplevel *m_toplevel = nullptr;
    Popup *m_popup = nullptr;
    uint32_t m_window = 0;
    uint32_t m_number = 0;
    uint32_t m_states = 0;
    std::deque<uint32_t> m_sent;
    uint32_t m_lastSent = 0;
    std::optional<Order> m_order;
    uint32_t m_forwarded = 0;
    std::optional<uint32_t> m_answer;
    bool m_answered = false;
    bool m_shown = false;
    bool m_modal = false;
    std::optional<Box> m_geometryPending;
    std::optional<Box> m_geometry;
    Extent m_size;
    std::optional<std::pair<float, float>> m_screenPosition;
    std::shared_ptr<WindowIcon> m_icon;
    std::optional<std::shared_ptr<WindowIcon>> m_pendingIcon;
    std::unique_ptr<Patience> m_patience;
};
}
