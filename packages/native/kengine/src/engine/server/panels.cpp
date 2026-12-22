// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "panels.h"

#include <algorithm>
#include <utility>

namespace kengine
{
void Panels::keep(PanelKeeper *keeper)
{
    m_keeper = keeper;
}

PanelKeeper *Panels::keeper() const
{
    return m_keeper;
}

const std::vector<Panel> &Panels::all() const
{
    return m_panels;
}

const Panel *Panels::find(uint32_t name) const
{
    const auto at = std::ranges::find(m_panels, name, &Panel::name);
    return at == m_panels.end() ? nullptr : &*at;
}

void Panels::show(std::vector<Panel> panels)
{
    if (panels == m_panels) {
        return;
    }
    m_panels = std::move(panels);
    for (PanelWatcher *watcher : m_watchers) {
        watcher->panelsChanged(m_panels);
    }
}

void Panels::light(uint32_t name, float level)
{
    for (PanelWatcher *watcher : m_watchers) {
        watcher->panelLit(name, level);
    }
}

void Panels::watch(PanelWatcher &watcher)
{
    m_watchers.push_back(&watcher);
}

void Panels::unwatch(PanelWatcher &watcher)
{
    std::erase(m_watchers, &watcher);
}
}
