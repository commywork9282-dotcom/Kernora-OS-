// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desktops.h"

#include <QObject>

namespace KWin
{
class VirtualDesktop final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(uint x11DesktopNumber READ number NOTIFY changed)

public:
    VirtualDesktop(const desk::DesktopData &data, QObject *parent);
    QString id() const { return m_data.id; }
    QString name() const { return m_data.name; }
    uint number() const { return m_data.position + 1; }
    void update(const desk::DesktopData &data);

Q_SIGNALS:
    void changed();

private:
    desk::DesktopData m_data;
};
}
