// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../patience.h"

#include "manager.h"

#include "../pictures.h"
#include "../surface.h"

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
    void undress();
    void release();
    void mapAgain();
    void painted();
    void rescale();
    void configureRequest(const xcb_configure_request_event_t &request);
    void restack(uint32_t mode, xcb_window_t sibling, bool tool);
    void moveResizeRequest(uint32_t flags, int32_t x, int32_t y, uint32_t width, uint32_t height);
    void geometry(const xcb_configure_notify_event_t &geometry);
    void focus();
    void activate(uint32_t timestamp, bool tool);
    void state(uint32_t action, xcb_atom_t first, xcb_atom_t second);
    void minimize();
    void moveResize(uint32_t direction, uint32_t serial);
    void showMenu(int32_t rootX, int32_t rootY);
    void close() override;
    void kill() override;
    void answered(uint32_t time);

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
    uint32_t root() const { return m_root; }
    xcb_window_t parent() const;
    void setParent();
    void setDesktop(std::string_view id);
    void publishDesktop();

private:
    void open();
    void follow();
    void dropRemains();
    void activateStartup();
    void got(xcb_atom_t name, const xcb_get_property_reply_t *reply);
    void setTitle();
    const std::string &title() const;
    std::string appName() const;
    void sendUserTime();
    void setProcess();
    void setOpacity();
    uint32_t process() const;
    void setApp();
    void setClass();
    void callOut();
    void setHints();
    void setLimits();
    void setFraming();
    void setIcon(const xcb_get_property_reply_t &reply);
    void setPixmap(xcb_pixmap_t pixmap, xcb_pixmap_t mask, uint32_t token);
    void readPixmap(xcb_pixmap_t pixmap, xcb_pixmap_t mask, uint32_t token, uint32_t width, uint32_t height);
    void readMask(xcb_pixmap_t mask, const std::shared_ptr<std::vector<uint32_t>> &points, const PictureSize &size);
    void sendIcon();
    void sendColours();
    void setState(uint32_t state, bool on);
    void maximise(uint32_t parts);
    void publishState();
    void publishActions();
    void sendProtocol(Atom protocol, uint32_t about = 0);
    void ping();
    uint32_t popupHint() const;
    uint32_t windowKind() const;
    void setManner();
    void applyGeometry(uint16_t mask);
    void notifyGeometry();
    struct Margins {
        uint32_t left = 0;
        uint32_t top = 0;
        uint32_t right = 0;
        uint32_t bottom = 0;
        uint32_t across() const { return left + right; }
        uint32_t along() const { return top + bottom; }
        bool operator==(const Margins &) const = default;
    };
    Margins margins() const;
    void marginsChanged(const Margins &before);
    void askPlace(uint32_t parts, int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t gravity);
    void fitLimits();
    void publishBorders();
    void acknowledge();

    void configure(uint32_t serial, float width, float height, uint32_t states, float scale) override;
    void placed(float, float) override {}
    void screens(uint32_t home, uint32_t main, std::span<const std::byte> all) override;
    void bounds(float, float) override {}
    void place(float x, float y) override;
    void borders(float left, float top, float right, float bottom) override;
    void number(uint32_t window) override;

    Manager &m_manager;
    xcb_window_t m_xid;
    uint64_t m_generation;
    bool m_unmanaged;
    XSurface *m_surface = nullptr;
    std::string m_startup;
    uint32_t m_window = 0;
    uint32_t m_root = 0;
    Surface::Remains m_remains;
    wl_event_source *m_dropping = nullptr;
    bool m_hung = false;
    bool m_down = false;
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
    bool m_skipPager = false;
    bool m_skipSwitcher = false;
    std::vector<xcb_atom_t> m_actions;
    bool m_modal = false;
    bool m_input = true;
    bool m_delete = false;
    bool m_takeFocus = false;
    bool m_pings = false;
    std::unique_ptr<Patience> m_patience;
    bool m_decorate = true;
    bool m_iconPending = false;
    bool m_iconDirty = false;
    bool m_classed = false;
    std::array<uint32_t, 4> m_limits{};
    Margins m_margins;
    Margins m_drawn;
    std::array<float, 4> m_borders{};
    bool m_framed = false;
    bool m_positioned = false;
    bool m_asked = false;
    bool m_polite = false;
    uint32_t m_used = UINT32_MAX;
    uint32_t m_timesAwaited = 0;
    bool m_called = false;
    uint32_t m_gravity = 3;
    uint32_t m_serial = 0;
    wl_event_source *m_late = nullptr;
    uint32_t m_process = 0;
    float m_opacity = 1;
    std::string m_machine;
    std::string m_title;
    std::string m_legacyTitle;
    std::string m_colours;
    std::string m_app;
    std::string m_gtkApp;
    std::string m_class;
    std::string m_instance;
    std::string m_role;
    std::shared_ptr<const Pictures> m_icon;
    std::shared_ptr<const Pictures> m_pixmapIcon;
    std::shared_ptr<const Pictures> m_sentIcon;
    uint32_t m_pixmapToken = 0;
    std::optional<std::array<float, 2>> m_contentPlace;
    Whereabouts m_screens;
    std::optional<uint32_t> m_requestedDesktop;
    std::optional<std::string> m_desktop;
};
}
