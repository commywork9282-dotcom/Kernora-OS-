// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desktops.h"
#include "window.h"

namespace desk
{
class DesktopItem final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(uint x11DesktopNumber READ number NOTIFY changed)

public:
    DesktopItem(const DesktopData &data, QObject *parent);
    QString id() const { return m_data.id; }
    QString name() const { return m_data.name; }
    uint number() const { return m_data.position + 1; }
    void update(const DesktopData &data);

Q_SIGNALS:
    void changed();

private:
    DesktopData m_data;
};

class DesktopWindow final : public KWin::Window
{
    Q_OBJECT
    Q_PROPERTY(QList<desk::DesktopItem *> desktops READ desktops NOTIFY desktopsChanged)
    Q_PROPERTY(bool onAllDesktops READ isOnAllDesktops NOTIFY desktopsChanged)

public:
    DesktopWindow(Desk &desk, uint32_t number, uint32_t process, uint32_t level, uint32_t hints);
    QList<DesktopItem *> desktops() const;
    bool isOnAllDesktops() const;

private:
    Desk &m_desk;
};
}
