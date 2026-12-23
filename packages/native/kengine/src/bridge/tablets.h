// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"

#include <map>
#include <memory>

namespace bridge
{
class Seat;
class Surface;

class Tablets
{
public:
    explicit Tablets(Seat &seat);
    ~Tablets();

    static void announce(wl_display *display);
    void bind(wl_resource *manager, uint32_t id);
    void device(uint32_t id, uint32_t group, uint32_t kind, uint32_t vendor, uint32_t product, uint32_t buttons,
                std::string_view name, std::string_view path, std::span<const std::byte> groups);
    void removed(uint32_t id);
    void tool(uint32_t id, uint32_t device, uint32_t type, uint64_t serial, uint64_t hardware, uint32_t capabilities);
    void shiftCursor(Surface &surface, int32_t x, int32_t y);
    void input(uint32_t serial, uint64_t time, uint32_t layer, uint32_t device, uint32_t tool, uint32_t phase,
               float x, float y, float pressure, float tiltX, float tiltY, uint32_t code, uint32_t pressed,
               uint32_t group, uint32_t mode, float value);

private:
    struct Device;
    struct Tool;
    struct Subscription;
    struct ToolResource;
    struct Cursor {
        Link<Surface> surface;
        uint32_t serial;
        int32_t x, y;
    };
    void setCursor(ToolResource &tool, uint32_t serial, wl_resource *surface, int32_t x, int32_t y);
    void sendCursor(uint32_t tool, const Cursor &cursor);
    void announceDevice(Subscription &subscription, const Device &device);
    Seat &m_seat;
    bool m_watching = false;
    std::vector<std::unique_ptr<Subscription>> m_subscriptions;
    std::map<uint32_t, Device> m_devices;
    std::map<uint32_t, Tool> m_tools;
    std::map<uint32_t, Cursor> m_cursors;
};
}
