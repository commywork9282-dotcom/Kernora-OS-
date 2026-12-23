// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "manager.h"

namespace bridge::x11
{
class Window final : private kdp::WindowEvents
{
public:
    Window(Manager &manager, xcb_window_t xid, bool unmanaged, uint64_t generation);
    ~Window() override;
    void read();
    void property(xcb_atom_t name);
    void pair(XSurface &surface);
    void unpair();
    void painted();
    void rescale();
    void configureRequest(const xcb_configure_request_event_t &request);
    void geometry(const xcb_configure_notify_event_t &geometry);
    void focus();
    void activate(uint32_t timestamp);
    void state(uint32_t action, xcb_atom_t first, xcb_atom_t second);
    void minimize();
    void moveResize(uint32_t direction, uint32_t serial);
    void showMenu(int32_t rootX, int32_t rootY);
    void close() override;
    void kill() override;

    uint64_t generation() const { return m_generation; }
    uint32_t global() const { return m_global; }
    uint32_t window() const { return m_window; }
    xcb_window_t xid() const { return m_xid; }
    int16_t x() const { return m_x; }
    int16_t y() const { return m_y; }
    bool unmanaged() const { return m_unmanaged; }
    bool configured() const { return m_configured; }
    bool hidden() const { return m_states & 16; }
    XSurface *surface() const { return m_surface; }
    xcb_window_t parent() const;
    void setParent();
    void setDesktop(std::string_view id);
    void publishDesktop();

private:
    void open();
    void activateStartup();
    void got(xcb_atom_t name, const xcb_get_property_reply_t *reply);
    void setTitle();
    void setProcess();
    void setOpacity();
    uint32_t process() const;
    void setApp();
    void setHints();
    void setLimits();
    void setFraming();
    void setIcon(const xcb_get_property_reply_t &reply);
    void sendIcon();
    void sendColours();
    void setState(uint32_t state, bool on);
    void publishState();
    void sendProtocol(Atom protocol);
    uint32_t popupHint() const;
    uint32_t windowKind() const;
    void setManner();
    void applyGeometry(uint16_t mask);
    void notifyGeometry();

    void configure(uint32_t serial, float width, float height, uint32_t states, float scale) override;
    void placed(float, float) override {}
    void bounds(float, float) override {}
    void place(float x, float y) override;
    void number(uint32_t window) override;

    Manager &m_manager;
    xcb_window_t m_xid;
    uint64_t m_generation;
    bool m_unmanaged;
    XSurface *m_surface = nullptr;
    std::string m_startup;
    uint32_t m_window = 0;
    uint32_t m_global = 0;
    bool m_configured = false;
    bool m_loaded = false;
    uint16_t m_geometryChanged = 0;
    int16_t m_x = 0;
    int16_t m_y = 0;
    uint16_t m_width = 1;
    uint16_t m_height = 1;
    uint32_t m_states = 0;
    uint32_t m_wanted = 0;
    xcb_window_t m_parent = XCB_WINDOW_NONE;
    xcb_atom_t m_type = XCB_ATOM_NONE;
    bool m_skip = false;
    bool m_modal = false;
    bool m_input = true;
    bool m_delete = false;
    bool m_takeFocus = false;
    bool m_decorate = true;
    bool m_iconPending = false;
    bool m_iconDirty = false;
    std::array<uint32_t, 4> m_limits{};
    uint32_t m_process = 0;
    float m_opacity = 1;
    std::string m_machine;
    std::string m_title;
    std::string m_legacyTitle;
    std::string m_colours;
    std::string m_app;
    std::string m_gtkApp;
    std::string m_class;
    kdp::UniqueFd m_icon;
    uint32_t m_iconWidth = 0;
    uint32_t m_iconHeight = 0;
    std::optional<std::array<float, 2>> m_contentPlace;
    std::optional<uint32_t> m_requestedDesktop;
    std::optional<std::string> m_desktop;
};
}
