// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "virtualdesktop.h"

namespace KWin
{
VirtualDesktop::VirtualDesktop(const desk::DesktopData &data, QObject *parent)
    : QObject(parent)
    , m_data(data)
{
}

void VirtualDesktop::update(const desk::DesktopData &data)
{
    if (m_data != data) {
        m_data = data;
        Q_EMIT changed();
    }
}
}
