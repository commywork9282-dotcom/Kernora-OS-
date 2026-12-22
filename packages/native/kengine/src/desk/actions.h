// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "workspace.h"

#include <functional>

namespace desk
{
class Actions final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")

public:
    explicit Actions(Desk &desk);

public Q_SLOTS:
    void showDesktop(bool show);
    void killWindow();
    int currentDesktop() const;

Q_SIGNALS:
    void showDesktopChanged(bool show);

private:
    void add(const QString &name, const QString &defaults, const QString &text, const std::function<void()> &run = {});
    void command(uint32_t command);
    void switchWindow(int x, int y);
    void attention();

    Desk &m_desk;
    KWin::Workspace m_workspace;
};
}
