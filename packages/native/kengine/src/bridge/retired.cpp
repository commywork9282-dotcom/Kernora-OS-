// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "retired.h"

#include <utility>

namespace bridge
{
namespace
{
constexpr int graceMilliseconds = 5000;
}

Retired::Entry::Entry(wl_global *removed)
    : global(removed)
    , timer(wl_event_loop_add_timer(wl_display_get_event_loop(wl_global_get_display(removed)), expired, this))
{
    wl_global_set_user_data(global, nullptr);
    wl_global_remove(global);
    if (timer) {
        wl_event_source_timer_update(timer, graceMilliseconds);
    } else {
        destroy();
    }
}

Retired::Entry::~Entry()
{
    destroy();
}

void Retired::Entry::destroy()
{
    if (timer) {
        wl_event_source_remove(std::exchange(timer, nullptr));
    }
    if (global) {
        wl_global_destroy(std::exchange(global, nullptr));
    }
}

int Retired::Entry::expired(void *data)
{
    static_cast<Entry *>(data)->destroy();
    return 0;
}

void Retired::add(wl_global *removed)
{
    std::erase_if(m_entries, [](const auto &entry) { return !entry->global; });
    m_entries.push_back(std::make_unique<Entry>(removed));
}

void Retired::clear()
{
    m_entries.clear();
}
}
