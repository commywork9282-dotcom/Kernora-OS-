// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>
#include <cstdint>
#include <memory>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
class Dmabuf
{
public:
    static std::unique_ptr<Dmabuf> read(uint64_t device, kdp::UniqueFd table, uint32_t count);
    void announce(wl_display *display);
    uint64_t device() const { return m_device; }
    bool knows(uint32_t format, uint64_t modifier) const;
    void describe(wl_resource *feedback) const;
    void list(wl_resource *manager) const;

private:
    struct Pair {
        uint32_t format = 0;
        uint32_t zero = 0;
        uint64_t modifier = 0;
    };
    uint64_t m_device = 0;
    kdp::UniqueFd m_table;
    std::vector<Pair> m_pairs;
};
}
