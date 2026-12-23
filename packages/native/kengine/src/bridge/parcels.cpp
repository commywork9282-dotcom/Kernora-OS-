// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "parcels.h"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-server-core.h>

namespace bridge
{
namespace
{
constexpr size_t mostParcels = 64;
constexpr int longestSilence = 10000;
}

struct Parcels::Parcel {
    ~Parcel()
    {
        for (wl_event_source *source : {writable, silence}) {
            if (source) {
                wl_event_source_remove(source);
            }
        }
    }

    bool write()
    {
        while (sent < data->size()) {
            const ssize_t written = ::write(to.get(), data->data() + sent, data->size() - sent);
            if (written < 0 && errno == EINTR) {
                continue;
            }
            if (written < 0 && errno == EAGAIN) {
                return true;
            }
            if (written <= 0) {
                return false;
            }
            sent += static_cast<size_t>(written);
        }
        return false;
    }

    Parcels &parcels;
    kdp::UniqueFd to;
    Data data;
    size_t sent = 0;
    wl_event_source *writable = nullptr;
    wl_event_source *silence = nullptr;
};

Parcels::Parcels(wl_event_loop *loop)
    : m_loop(loop)
{
}

Parcels::~Parcels() = default;

size_t Parcels::underWay() const
{
    return m_parcels.size();
}

void Parcels::send(kdp::UniqueFd to, Data data)
{
    const int flags = fcntl(to.get(), F_GETFL);
    if (!data || m_parcels.size() >= mostParcels || flags < 0 || fcntl(to.get(), F_SETFL, flags | O_NONBLOCK) < 0) {
        return;
    }
    auto parcel = std::make_unique<Parcel>(*this, std::move(to), std::move(data));
    if (!parcel->write()) {
        return;
    }
    parcel->writable = wl_event_loop_add_fd(
        m_loop, parcel->to.get(), WL_EVENT_WRITABLE,
        [](int, uint32_t, void *given) {
            auto *self = static_cast<Parcel *>(given);
            if (self->write()) {
                wl_event_source_timer_update(self->silence, longestSilence);
            } else {
                self->parcels.drop(self);
            }
            return 0;
        },
        parcel.get());
    parcel->silence = wl_event_loop_add_timer(
        m_loop,
        [](void *given) {
            auto *self = static_cast<Parcel *>(given);
            self->parcels.drop(self);
            return 0;
        },
        parcel.get());
    if (parcel->writable && parcel->silence) {
        wl_event_source_timer_update(parcel->silence, longestSilence);
        m_parcels.push_back(std::move(parcel));
    }
}

void Parcels::drop(const Parcel *parcel)
{
    std::erase_if(m_parcels, [parcel](const auto &each) { return each.get() == parcel; });
}
}
