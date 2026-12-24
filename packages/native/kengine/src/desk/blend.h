// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>

namespace desk
{
class Desk;
class Effects;

class Blend final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.BlendChanges")

public:
    static QString path();

    Blend(Desk &desk, const Effects &effects);

public Q_SLOTS:
    void start(int delay = 300);

private:
    Desk &m_desk;
    const Effects &m_effects;
};
}
