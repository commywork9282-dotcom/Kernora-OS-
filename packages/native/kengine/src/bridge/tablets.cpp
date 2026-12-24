// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tablets.h"

#include "bridge.h"
#include "seat.h"
#include "surface.h"
#include "../engine/server/tablets.h"

#include <tablet-v2-server.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>

namespace bridge
{
namespace
{
using kengine::TabletPhase;
using Resource = wl_resource;

struct Handle {
    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle()
    {
        if (resource) {
            wl_list_remove(&gone.link);
        }
    }

    void track(Resource *value)
    {
        resource = value;
        if (resource) {
            gone.notify = [](wl_listener *listener, void *) {
                Handle *self = wl_container_of(listener, self, gone);
                wl_list_remove(&listener->link);
                self->resource = nullptr;
            };
            wl_resource_add_destroy_listener(resource, &gone);
        }
    }

    Resource *resource = nullptr;
    wl_listener gone{};
};

wl_fixed_t fixed(double value)
{
    constexpr double limit = INT32_MAX / 256.0;
    return wl_fixed_from_double(std::clamp(value, -limit, limit));
}

uint32_t fixedFraction(float value)
{
    return std::lround(std::clamp(value, 0.0f, 1.0f) * 65535);
}

const struct zwp_tablet_seat_v2_interface seatCalls{letGo};
const struct zwp_tablet_v2_interface tabletCalls{letGo};
const struct zwp_tablet_pad_group_v2_interface groupCalls{letGo};
const struct zwp_tablet_pad_v2_interface padCalls{
    .set_feedback = [](wl_client *, Resource *, uint32_t, const char *, uint32_t) {},
    .destroy = letGo,
};
const struct zwp_tablet_pad_ring_v2_interface ringCalls{
    .set_feedback = [](wl_client *, Resource *, const char *, uint32_t) {},
    .destroy = letGo,
};
const struct zwp_tablet_pad_strip_v2_interface stripCalls{
    .set_feedback = [](wl_client *, Resource *, const char *, uint32_t) {},
    .destroy = letGo,
};

struct PadGroup {
    uint32_t modes = 0;
    uint32_t mode = 0;
    std::array<std::vector<uint32_t>, 3> controls;
};

bool decodeGroups(std::span<const std::byte> data, std::vector<PadGroup> &groups)
{
    const auto word = [&data]() {
        uint32_t value = 0;
        std::memcpy(&value, data.data(), sizeof(value));
        data = data.subspan(sizeof(value));
        return value;
    };
    while (!data.empty()) {
        if (data.size() < 20 || groups.size() >= 16) {
            return false;
        }
        PadGroup group;
        group.modes = word();
        group.mode = word();
        const std::array<uint32_t, 3> counts{word(), word(), word()};
        if (!group.modes || group.modes > 64 || group.mode >= group.modes || counts[0] > 256 || counts[1] > 32 || counts[2] > 32
            || data.size() < sizeof(uint32_t) * (counts[0] + counts[1] + counts[2])) {
            return false;
        }
        for (size_t kind = 0; kind < counts.size(); ++kind) {
            for (uint32_t index = 0; index < counts[kind]; ++index) {
                group.controls[kind].push_back(word());
            }
        }
        groups.push_back(std::move(group));
    }
    return true;
}
}

struct Tablets::Device {
    uint32_t id;
    uint32_t kind;
    uint32_t vendor;
    uint32_t product;
    uint32_t buttons;
    std::string name;
    std::string path;
    std::vector<PadGroup> groups;
};

struct Tablets::Tool {
    uint32_t device;
    uint32_t type;
    uint64_t serial;
    uint64_t hardware;
    uint32_t capabilities;
};

struct Tablets::ToolResource {
    ToolResource(Tablets &tablets, uint32_t number, uint32_t deviceId)
        : owner(tablets), id(number), device(deviceId) {}

    void cursor(uint32_t serial, Resource *target, int32_t x, int32_t y)
    {
        owner.setCursor(*this, serial, target, x, y);
    }

    Tablets &owner;
    Handle handle;
    uint32_t id;
    uint32_t device;
    uint32_t proximity = 0;
    bool down = false;
    std::set<uint32_t> buttons;
};

struct Tablets::Subscription {
    struct Group {
        Handle handle;
        uint32_t modes = 0;
        uint32_t mode = 0;
    };
    struct DeviceResources {
        Handle tablet;
        Handle pad;
        Link<Surface> padSurface;
        std::vector<std::unique_ptr<Group>> groups;
        std::map<uint32_t, Handle> rings;
        std::map<uint32_t, Handle> strips;
    };

    Handle seat;
    std::map<uint32_t, DeviceResources> devices;
    std::map<uint32_t, std::unique_ptr<ToolResource>> tools;
    std::vector<std::unique_ptr<ToolResource>> retiredTools;
};

Tablets::Tablets(Seat &seat) : m_seat(seat) {}
Tablets::~Tablets() = default;

void Tablets::setCursor(ToolResource &tool, uint32_t serial, Resource *target, int32_t x, int32_t y)
{
    if (!tool.proximity || serial != tool.proximity) {
        return;
    }
    auto *surface = from<Surface>(target);
    if (surface && (surface->role() || !surface->take(RoleKind::Cursor))) {
        wl_resource_post_error(tool.handle.resource, ZWP_TABLET_TOOL_V2_ERROR_ROLE, "the surface has another role");
        return;
    }
    if (surface) {
        surface->followPointer();
    }
    constexpr int32_t limit = 1024;
    const Cursor cursor{surface ? surface->link() : Link<Surface>{}, serial, std::clamp(x, -limit, limit), std::clamp(y, -limit, limit)};
    m_cursors.insert_or_assign(tool.id, cursor);
    m_seat.m_client.commit({}, false);
    sendCursor(tool.id, cursor);
}

void Tablets::sendCursor(uint32_t tool, const Cursor &cursor)
{
    const auto *surface = cursor.surface.get();
    const float scale = m_seat.m_client.bridge().xscale(m_seat.m_client.wayland());
    kdp::seat::set_tablet_cursor(m_seat.m_client.channel(), m_seat.id(), tool, cursor.serial, surface ? surface->node() : 0,
                                 static_cast<float>(cursor.x) / scale, static_cast<float>(cursor.y) / scale);
}

void Tablets::shiftCursor(Surface &surface, int32_t x, int32_t y)
{
    constexpr int64_t limit = 1024;
    for (auto &[tool, cursor] : m_cursors) {
        if (cursor.surface.get() == &surface) {
            cursor.x = std::clamp(int64_t{cursor.x} - x, -limit, limit);
            cursor.y = std::clamp(int64_t{cursor.y} - y, -limit, limit);
            sendCursor(tool, cursor);
        }
    }
}

void Tablets::announce(wl_display *display)
{
    static const struct zwp_tablet_manager_v2_interface calls{
        .get_tablet_seat = [](wl_client *, Resource *manager, uint32_t id, Resource *seat) {
            from<Seat>(seat)->tablets().bind(manager, id);
        },
        .destroy = letGo,
    };
    wl_global_create(display, &zwp_tablet_manager_v2_interface, 2, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zwp_tablet_manager_v2_interface, &calls, static_cast<int>(version), id);
    });
}

void Tablets::bind(Resource *manager, uint32_t id)
{
    std::erase_if(m_subscriptions, [](const auto &subscription) {
        return !subscription->seat.resource && subscription->devices.empty() && subscription->tools.empty() && subscription->retiredTools.empty();
    });
    if (m_subscriptions.size() >= 8) {
        wl_resource_post_no_memory(manager);
        return;
    }
    auto subscription = std::make_unique<Subscription>();
    subscription->seat.track(makePlain(m_seat.m_client.wayland(), zwp_tablet_seat_v2_interface, &seatCalls,
                                        wl_resource_get_version(manager), id));
    if (!subscription->seat.resource) {
        return;
    }
    for (const auto &[number, tablet] : m_devices) {
        announceDevice(*subscription, tablet);
    }
    m_subscriptions.push_back(std::move(subscription));
    if (!m_watching) {
        m_watching = true;
        kdp::seat::watch_tablets(m_seat.m_client.channel(), m_seat.id());
    }
}

void Tablets::announceDevice(Subscription &subscription, const Device &device)
{
    Resource *seat = subscription.seat.resource;
    if (!seat) {
        return;
    }
    auto &objects = subscription.devices[device.id];
    auto *client = m_seat.m_client.wayland();
    const int version = wl_resource_get_version(seat);
    if (device.kind & kengine::TabletPenDevice) {
        auto *tablet = makePlain(client, zwp_tablet_v2_interface, &tabletCalls, version, 0);
        if (tablet) {
            objects.tablet.track(tablet);
            zwp_tablet_seat_v2_send_tablet_added(seat, tablet);
            zwp_tablet_v2_send_name(tablet, device.name.c_str());
            zwp_tablet_v2_send_id(tablet, device.vendor, device.product);
            zwp_tablet_v2_send_path(tablet, device.path.c_str());
            zwp_tablet_v2_send_done(tablet);
        }
    }
    if (!(device.kind & kengine::TabletPadDevice)) {
        return;
    }
    auto *pad = makePlain(client, zwp_tablet_pad_v2_interface, &padCalls, version, 0);
    if (!pad) {
        return;
    }
    objects.pad.track(pad);
    zwp_tablet_seat_v2_send_pad_added(seat, pad);
    zwp_tablet_pad_v2_send_path(pad, device.path.c_str());
    if (device.buttons) {
        zwp_tablet_pad_v2_send_buttons(pad, device.buttons);
    }
    for (const auto &description : device.groups) {
        auto group = std::make_unique<Subscription::Group>();
        group->modes = description.modes;
        group->mode = description.mode;
        auto *resource = makePlain(client, zwp_tablet_pad_group_v2_interface, &groupCalls, version, 0);
        group->handle.track(resource);
        objects.groups.push_back(std::move(group));
        if (!resource) {
            continue;
        }
        zwp_tablet_pad_v2_send_group(pad, resource);
        auto &buttons = description.controls[0];
        wl_array array{buttons.size() * sizeof(uint32_t), 0, const_cast<uint32_t *>(buttons.data())};
        zwp_tablet_pad_group_v2_send_buttons(resource, &array);
        for (uint32_t number : description.controls[1]) {
            if (auto *ring = makePlain(client, zwp_tablet_pad_ring_v2_interface, &ringCalls, version, 0)) {
                objects.rings[number].track(ring);
                zwp_tablet_pad_group_v2_send_ring(resource, ring);
            }
        }
        for (uint32_t number : description.controls[2]) {
            if (auto *strip = makePlain(client, zwp_tablet_pad_strip_v2_interface, &stripCalls, version, 0)) {
                objects.strips[number].track(strip);
                zwp_tablet_pad_group_v2_send_strip(resource, strip);
            }
        }
        zwp_tablet_pad_group_v2_send_modes(resource, description.modes);
        zwp_tablet_pad_group_v2_send_done(resource);
    }
    zwp_tablet_pad_v2_send_done(pad);
}

void Tablets::device(uint32_t id, uint32_t, uint32_t kind, uint32_t vendor, uint32_t product, uint32_t buttons,
                     std::string_view name, std::string_view path, std::span<const std::byte> groups)
{
    Device info{id, kind, vendor, product, buttons, std::string(name), std::string(path), {}};
    if (!id || m_devices.size() >= 64 || buttons > 256 || !decodeGroups(groups, info.groups)
        || ((kind & kengine::TabletPadDevice) && info.groups.empty())) {
        return;
    }
    const auto [entry, added] = m_devices.emplace(id, std::move(info));
    if (added) {
        for (const auto &subscription : m_subscriptions) {
            announceDevice(*subscription, entry->second);
        }
    }
}

void Tablets::removed(uint32_t id)
{
    m_devices.erase(id);
    std::erase_if(m_tools, [&](const auto &entry) {
        if (entry.second.device != id) {
            return false;
        }
        m_cursors.erase(entry.first);
        return true;
    });
    for (const auto &subscription : m_subscriptions) {
        const auto removed = subscription->devices.extract(id);
        if (removed) {
            const auto &objects = removed.mapped();
            if (objects.tablet.resource) {
                zwp_tablet_v2_send_removed(objects.tablet.resource);
            }
            if (objects.pad.resource) {
                zwp_tablet_pad_v2_send_removed(objects.pad.resource);
            }
        }
        auto &retired = subscription->retiredTools;
        std::erase_if(retired, [](const auto &tool) { return !tool->handle.resource; });
        for (auto it = subscription->tools.begin(); it != subscription->tools.end();) {
            if (it->second->device == id) {
                if (it->second->handle.resource) {
                    zwp_tablet_tool_v2_send_removed(it->second->handle.resource);
                    it->second->proximity = 0;
                    retired.push_back(std::move(it->second));
                }
                it = subscription->tools.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void Tablets::tool(uint32_t id, uint32_t device, uint32_t type, uint64_t serial, uint64_t hardware, uint32_t capabilities)
{
    if (id && m_devices.contains(device) && m_tools.size() < 256) {
        m_tools.try_emplace(id, Tool{device, type, serial, hardware, capabilities});
    }
}

void Tablets::input(uint32_t serial, uint64_t time, uint32_t layer, uint32_t device, uint32_t toolId, uint32_t phase,
                    float x, float y, float pressure, float tiltX, float tiltY, uint32_t code, uint32_t pressed,
                    uint32_t group, uint32_t mode, float value)
{
    const auto use = static_cast<TabletPhase>(phase);
    if (use == TabletPhase::ProximityOut) {
        m_cursors.erase(toolId);
    }
    auto surface = m_seat.byPicture(layer);
    if (use == TabletPhase::PadEnter && m_seat.m_focus && m_seat.m_focus->surface && m_seat.m_focus->surface->root() == layer) {
        surface = m_seat.m_focus->surface;
    }
    const uint32_t ms = time / 1000000;
    for (const auto &subscription : m_subscriptions) {
        const auto found = subscription->devices.find(device);
        if (found == subscription->devices.end()) {
            continue;
        }
        auto &deviceObjects = found->second;
        auto *tablet = deviceObjects.tablet.resource;
        if (!toolId) {
            auto *pad = deviceObjects.pad.resource;
            if (!pad) {
                continue;
            }
            if (use == TabletPhase::PadEnter && surface) {
                const auto associated = subscription->devices.find(code);
                if (associated != subscription->devices.end() && associated->second.tablet.resource) {
                    deviceObjects.padSurface = surface;
                    if (group < deviceObjects.groups.size() && mode < deviceObjects.groups[group]->modes) {
                        deviceObjects.groups[group]->mode = mode;
                    }
                    zwp_tablet_pad_v2_send_enter(pad, serial, associated->second.tablet.resource, surface->resource());
                    for (auto &item : deviceObjects.groups) {
                        if (item->handle.resource) {
                            zwp_tablet_pad_group_v2_send_mode_switch(item->handle.resource, ms, serial, item->mode);
                        }
                    }
                }
            } else if (use == TabletPhase::PadLeave) {
                if (deviceObjects.padSurface) {
                    zwp_tablet_pad_v2_send_leave(pad, serial, deviceObjects.padSurface->resource());
                }
                deviceObjects.padSurface = {};
            } else if (deviceObjects.padSurface && group < deviceObjects.groups.size()) {
                auto &item = *deviceObjects.groups[group];
                if (!item.handle.resource || mode >= item.modes) {
                    continue;
                }
                if (std::exchange(item.mode, mode) != mode) {
                    zwp_tablet_pad_group_v2_send_mode_switch(item.handle.resource, ms, serial, mode);
                }
                if (use == TabletPhase::PadButton && code < m_devices.at(device).buttons) {
                    zwp_tablet_pad_v2_send_button(pad, ms, code, pressed);
                } else if (use == TabletPhase::PadRing) {
                    const auto ring = deviceObjects.rings.find(code);
                    if (ring != deviceObjects.rings.end() && ring->second.resource) {
                        auto *resource = ring->second.resource;
                        if (pressed) {
                            zwp_tablet_pad_ring_v2_send_source(resource, ZWP_TABLET_PAD_RING_V2_SOURCE_FINGER);
                        }
                        if (value < 0) {
                            zwp_tablet_pad_ring_v2_send_stop(resource);
                        } else {
                            zwp_tablet_pad_ring_v2_send_angle(resource, fixed(std::clamp(value, 0.0f, 360.0f)));
                        }
                        zwp_tablet_pad_ring_v2_send_frame(resource, ms);
                    }
                } else if (use == TabletPhase::PadStrip) {
                    const auto strip = deviceObjects.strips.find(code);
                    if (strip != deviceObjects.strips.end() && strip->second.resource) {
                        auto *resource = strip->second.resource;
                        if (pressed) {
                            zwp_tablet_pad_strip_v2_send_source(resource, ZWP_TABLET_PAD_STRIP_V2_SOURCE_FINGER);
                        }
                        if (value < 0) {
                            zwp_tablet_pad_strip_v2_send_stop(resource);
                        } else {
                            zwp_tablet_pad_strip_v2_send_position(resource, fixedFraction(value));
                        }
                        zwp_tablet_pad_strip_v2_send_frame(resource, ms);
                    }
                }
            }
            continue;
        }

        const auto description = m_tools.find(toolId);
        if (description == m_tools.end()) {
            continue;
        }
        const auto &tool = description->second;
        auto foundTool = subscription->tools.find(toolId);
        if (foundTool != subscription->tools.end() && !foundTool->second->handle.resource) {
            foundTool = subscription->tools.erase(foundTool);
        }
        if (foundTool == subscription->tools.end()) {
            auto *seat = subscription->seat.resource;
            if (use != TabletPhase::ProximityIn || !seat || !surface || !tablet) {
                continue;
            }
            std::erase_if(subscription->retiredTools, [](const auto &old) { return !old->handle.resource; });
            if (subscription->retiredTools.size() >= 256) {
                wl_resource_post_no_memory(seat);
                continue;
            }
            static const struct zwp_tablet_tool_v2_interface toolCalls{
                .set_cursor = on<&ToolResource::cursor>,
                .destroy = letGo,
            };
            auto objects = std::make_unique<ToolResource>(*this, toolId, device);
            auto *resource = makePlain(m_seat.m_client.wayland(), zwp_tablet_tool_v2_interface, &toolCalls,
                                       wl_resource_get_version(seat), 0, objects.get());
            if (!resource) {
                continue;
            }
            objects->handle.track(resource);
            foundTool = subscription->tools.emplace(toolId, std::move(objects)).first;
            zwp_tablet_seat_v2_send_tool_added(seat, resource);
            zwp_tablet_tool_v2_send_type(resource, tool.type);
            if (tool.serial) {
                zwp_tablet_tool_v2_send_hardware_serial(resource, tool.serial >> 32, tool.serial);
            }
            if (tool.hardware) {
                zwp_tablet_tool_v2_send_hardware_id_wacom(resource, tool.hardware >> 32, tool.hardware);
            }
            if (tool.capabilities & kengine::TabletPressure) {
                zwp_tablet_tool_v2_send_capability(resource, ZWP_TABLET_TOOL_V2_CAPABILITY_PRESSURE);
            }
            if (tool.capabilities & kengine::TabletTilt) {
                zwp_tablet_tool_v2_send_capability(resource, ZWP_TABLET_TOOL_V2_CAPABILITY_TILT);
            }
            zwp_tablet_tool_v2_send_done(resource);
        }

        auto &objects = *foundTool->second;
        auto *resource = objects.handle.resource;
        if (use == TabletPhase::ProximityIn) {
            if (!surface || !tablet) {
                continue;
            }
            zwp_tablet_tool_v2_send_proximity_in(resource, serial, tablet, surface->resource());
            objects.proximity = serial;
        } else if (!objects.proximity) {
            continue;
        }
        if (use == TabletPhase::ProximityOut) {
            for (uint32_t button : objects.buttons) {
                zwp_tablet_tool_v2_send_button(resource, serial, button, ZWP_TABLET_TOOL_V2_BUTTON_STATE_RELEASED);
            }
            objects.buttons.clear();
            if (std::exchange(objects.down, false)) {
                zwp_tablet_tool_v2_send_up(resource);
            }
            zwp_tablet_tool_v2_send_proximity_out(resource);
            objects.proximity = 0;
        } else if (use == TabletPhase::Button) {
            if (pressed) {
                objects.buttons.insert(code);
            } else {
                objects.buttons.erase(code);
            }
            zwp_tablet_tool_v2_send_button(resource, serial, code, pressed);
        } else {
            const double scale = m_seat.m_client.bridge().xscale(m_seat.m_client.wayland());
            zwp_tablet_tool_v2_send_motion(resource, fixed(x * scale), fixed(y * scale));
            if (tool.capabilities & kengine::TabletPressure) {
                zwp_tablet_tool_v2_send_pressure(resource, fixedFraction(pressure));
            }
            if (tool.capabilities & kengine::TabletTilt) {
                zwp_tablet_tool_v2_send_tilt(resource, fixed(tiltX), fixed(tiltY));
            }
            if (use == TabletPhase::Down) {
                objects.down = true;
                zwp_tablet_tool_v2_send_down(resource, serial);
            } else if (use == TabletPhase::Up) {
                objects.down = false;
                zwp_tablet_tool_v2_send_up(resource);
            }
        }
        zwp_tablet_tool_v2_send_frame(resource, ms);
    }
}

Tablets &Seat::tablets()
{
    if (!m_tablets) {
        m_tablets = std::make_unique<Tablets>(*this);
    }
    return *m_tablets;
}

void Seat::tablet_device(uint32_t id, uint32_t group, uint32_t kind, uint32_t vendor, uint32_t product, uint32_t buttons,
                         std::string_view name, std::string_view path, std::span<const std::byte> groups)
{
    tablets().device(id, group, kind, vendor, product, buttons, name, path, groups);
}

void Seat::tablet_removed(uint32_t id)
{
    tablets().removed(id);
}

void Seat::tablet_tool(uint32_t id, uint32_t device, uint32_t type, uint64_t serial, uint64_t hardware, uint32_t capabilities)
{
    tablets().tool(id, device, type, serial, hardware, capabilities);
}

void Seat::tablet_input(uint32_t serial, uint64_t time, uint32_t layer, uint32_t device, uint32_t tool, uint32_t phase,
                        float x, float y, float pressure, float tiltX, float tiltY, uint32_t code, uint32_t pressed,
                        uint32_t group, uint32_t mode, float value)
{
    tablets().input(serial, time, layer, device, tool, phase, x, y, pressure, tiltX, tiltY, code, pressed, group, mode, value);
}
}
