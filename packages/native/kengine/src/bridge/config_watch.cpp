// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "config_watch.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <settings.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace bridge
{
ConfigWatch::ConfigWatch(wl_event_loop *loop, std::string file, std::function<void()> changed)
    : m_loop(loop)
    , m_file(std::move(file))
    , m_changed(std::move(changed))
{
    open();
}

ConfigWatch::~ConfigWatch()
{
    if (m_source) {
        wl_event_source_remove(m_source);
    }
}

void ConfigWatch::open()
{
    kdp::UniqueFd watch(inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    if (!watch) {
        return;
    }
    std::map<int, std::map<std::string, bool>> names;
    for (const auto &file : kengine::Settings::places(m_file)) {
        const auto config = std::filesystem::path(file).lexically_normal();
        for (auto path = config; path.has_relative_path(); path = path.parent_path()) {
            const auto folder = path.parent_path();
            const int id = inotify_add_watch(watch.get(), folder.c_str(),
                IN_ONLYDIR | IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF);
            if (id >= 0) {
                names[id][path.filename().string()] |= path != config;
                break;
            }
        }
    }
    auto *source = wl_event_loop_add_fd(m_loop, watch.get(), WL_EVENT_READABLE, [](int, uint32_t, void *data) {
        static_cast<ConfigWatch *>(data)->read();
        return 0;
    }, this);
    if (source) {
        if (m_source) {
            wl_event_source_remove(m_source);
        }
        m_source = source;
        m_watch = std::move(watch);
        m_names = std::move(names);
    }
}

void ConfigWatch::read()
{
    std::array<char, 8192> events;
    const ssize_t count = ::read(m_watch.get(), events.data(), events.size());
    bool changed = false;
    for (ssize_t offset = 0; count - offset >= static_cast<ssize_t>(sizeof(inotify_event));) {
        inotify_event event;
        std::memcpy(&event, events.data() + offset, sizeof(event));
        offset += sizeof(event);
        bool moved = event.mask & (IN_IGNORED | IN_Q_OVERFLOW | IN_MOVE_SELF | IN_DELETE_SELF);
        const auto watched = m_names.find(event.wd);
        if (!moved && event.len && watched != m_names.end()) {
            if (const auto name = watched->second.find(events.data() + offset); name != watched->second.end()) {
                moved = name->second;
                changed = changed || !(event.mask & IN_CREATE);
            }
        }
        if (moved) {
            open();
            changed = true;
            break;
        }
        offset += event.len;
    }
    if (changed) {
        m_changed();
    }
}
}
