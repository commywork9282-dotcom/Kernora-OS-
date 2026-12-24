// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSet>

#include <cstdint>

namespace desk
{
class Desk;

class TaskRows final : public QObject
{
    Q_OBJECT

public:
    explicit TaskRows(Desk &desk);

private:
    void later(uint32_t window);
    void publish();
    void nameRow(uint32_t window);

    Desk &m_desk;
    QSet<uint32_t> m_changed;
    QSet<uint32_t> m_named;
};
}
