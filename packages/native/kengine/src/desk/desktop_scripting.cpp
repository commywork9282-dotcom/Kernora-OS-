// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop_scripting.h"

#include "desk.h"

namespace desk
{
DesktopItem::DesktopItem(const DesktopData &data, QObject *parent)
    : QObject(parent)
    , m_data(data)
{
}

void DesktopItem::update(const DesktopData &data)
{
    if (m_data != data) {
        m_data = data;
        Q_EMIT changed();
    }
}

DesktopWindow::DesktopWindow(Desk &desk, uint32_t number, uint32_t process, uint32_t level, uint32_t hints)
    : KWin::Window(&desk, number, process, level, hints)
    , m_desk(desk)
{
}

QList<DesktopItem *> DesktopWindow::desktops() const
{
    QList<DesktopItem *> result;
    if (const auto *manager = m_desk.desktopManager()) {
        for (const auto &id : m_desk.windowDesktops(number())) {
            if (auto *item = manager->desktopItem(id)) {
                result.append(item);
            }
        }
    }
    return result;
}

bool DesktopWindow::isOnAllDesktops() const
{
    return m_desk.windowDesktops(number()).isEmpty();
}
}
