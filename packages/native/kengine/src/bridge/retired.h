// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <vector>
#include <wayland-server.h>

namespace bridge
{
class Retired
{
public:
    void add(wl_global *removed);
    void clear();

private:
    struct Entry {
        explicit Entry(wl_global *removed);
        ~Entry();
        Entry(const Entry &) = delete;
        Entry &operator=(const Entry &) = delete;
        void destroy();
        static int expired(void *data);

        wl_global *global;
        wl_event_source *timer;
    };

    std::vector<std::unique_ptr<Entry>> m_entries;
};
}
