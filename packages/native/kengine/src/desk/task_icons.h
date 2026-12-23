// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSet>

#include <cstdint>

namespace desk
{
class Desk;

class TaskIcons final : public QObject
{
    Q_OBJECT

public:
    explicit TaskIcons(Desk &desk);

private:
    void later(uint32_t window);
    void publish();

    Desk &m_desk;
    QSet<uint32_t> m_changed;
};
}
