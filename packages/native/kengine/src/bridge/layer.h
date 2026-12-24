// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "surface.h"

#include <deque>
#include <optional>
#include <string>

namespace bridge
{
class LayerSurface final : public Role, public Linked<LayerSurface>, private kdp::WindowEvents
{
public:
    static void announce(wl_display *display);

    LayerSurface(wl_resource *resource, Surface &surface, uint32_t output, uint32_t layer, const char *scope);
    ~LayerSurface() override;

    void set_size(uint32_t width, uint32_t height);
    void set_anchor(uint32_t anchor);
    void set_exclusive_zone(int32_t zone);
    void set_margin(int32_t top, int32_t right, int32_t bottom, int32_t left);
    void set_keyboard_interactivity(uint32_t mode);
    void get_popup(wl_resource *popup);
    void ack_configure(uint32_t serial);
    void set_layer(uint32_t layer);
    void set_exclusive_edge(uint32_t edge);
    bool hasScreenEdge() const;
    void setScreenEdge(wl_resource *resource);
    void hideAtEdge(uint32_t edge);

    bool mayCommit(bool content) override;
    void applied() override;
    bool waits() const override;
    bool hidden() const override;
    void surfaceGone() override;
    uint32_t window() const override;
    uint32_t number() const override;

private:
    struct Dock {
        uint32_t layer = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t anchor = 0;
        uint32_t edge = 0;
        int32_t zone = 0;
        int32_t left = 0;
        int32_t top = 0;
        int32_t right = 0;
        int32_t bottom = 0;
        uint32_t keys = 0;
        bool operator==(const Dock &) const = default;
    };
    void open();
    void shut();
    void tell();
    uint32_t level() const;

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
    Link<Surface> m_surface;
    uint32_t m_output;
    std::string m_scope;
    Dock m_pending;
    std::optional<Dock> m_dock;
    uint32_t m_window = 0;
    uint32_t m_number = 0;
    std::deque<uint32_t> m_sent;
    std::optional<uint32_t> m_answer;
    bool m_answered = false;
    bool m_shown = false;
    Extent m_size;
    wl_resource *m_screenEdge = nullptr;
    uint32_t m_hideEdge = 0;
};
}
