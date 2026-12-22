// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "accelerator.h"
#include "effects.h"
#include "nightlight.h"
#include "switcher.h"
#include "workspace.h"

#include <QAction>

#include <functional>
#include <map>
#include <memory>

namespace desk
{
class Actions final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")

public:
    Actions(KWin::Stage &stage, NightLight &nightLight, KWin::TabBox &tabBox, Effects &effects, Accelerator &accelerator);

public Q_SLOTS:
    void showDesktop(bool show);
    void killWindow();
    int currentDesktop() const;
    void reconfigure();

Q_SIGNALS:
    void showDesktopChanged(bool show);

private:
    void offer(const QString &effect, bool on);
    QAction *add(const QString &name, const QString &defaults, const QString &text, const std::function<void()> &run = {});
    void command(uint32_t command);
    void switchWindow(int x, int y);
    void attention();

    Desk &m_desk;
    Effects &m_effects;
    Accelerator &m_accelerator;
    std::map<QByteArray, std::function<void()>> m_runs;
    std::multimap<QString, std::unique_ptr<QAction>> m_offered;
    KWin::TabBox &m_tabBox;
    KWin::Workspace m_workspace;
};
}
