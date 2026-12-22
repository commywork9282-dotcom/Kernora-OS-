// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"

#include <string>
#include <vector>

namespace bridge
{
class Seat;
class Source;

class Selection
{
public:
    enum class Kind : uint32_t {
        Clipboard = 1,
        Primary = 2,
    };
    static void announce(wl_display *display);
    Selection(Client &client, Seat &seat, Kind kind);
    ~Selection();

    void addDevice(wl_resource *device);
    void forgetDevice(wl_resource *device);
    using Send = void (*)(wl_resource *, const char *, int32_t);
    using Cancel = void (*)(wl_resource *);
    using Changed = void (*)(wl_resource *, Selection &, uint32_t, const std::vector<std::string> &);

    static void makeSource(wl_client *client, const wl_interface &interface, uint32_t id, Send send, Cancel cancel);
    bool offer(wl_resource *source, uint32_t serial);
    void awaitSnapshot();
    void watch(wl_resource *device, Changed changed);
    void unwatch(wl_resource *device);
    void receive(uint32_t number, const char *type, kdp::UniqueFd to);
    void set(uint32_t number, std::string_view types);
    void show();
    Kind kind() const;

private:
    void showTo(wl_resource *device);

    Client &m_client;
    Seat &m_seat;
    Kind m_kind;
    std::vector<wl_resource *> m_devices;
    struct Watch {
        wl_resource *device;
        Changed changed;
    };
    std::vector<Watch> m_watchers;
    bool m_known = false;
    uint32_t m_number = 0;
    std::vector<std::string> m_types;
};
}
