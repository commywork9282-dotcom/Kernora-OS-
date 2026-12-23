// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <cstddef>
#include <memory>
#include <vector>

struct wl_event_loop;

namespace bridge
{
class Parcels
{
public:
    using Data = std::shared_ptr<const std::vector<std::byte>>;

    explicit Parcels(wl_event_loop *loop);
    ~Parcels();

    void send(kdp::UniqueFd to, Data data);
    size_t underWay() const;

private:
    struct Parcel;
    void drop(const Parcel *parcel);

    wl_event_loop *m_loop;
    std::vector<std::unique_ptr<Parcel>> m_parcels;
};
}
