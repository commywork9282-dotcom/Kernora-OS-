// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "accelerator.h"
#include "effects.h"
#include "message.h"
#include "nightlight.h"
#include "rule_keeper.h"
#include "switcher.h"
#include "workspace.h"

#include <QAction>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QVariantMap>

#include <functional>
#include <map>
#include <memory>

namespace desk
{
class Desktops;
class Actions final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")
    Q_PROPERTY(bool showingDesktop READ showingDesktop NOTIFY showingDesktopChanged)

public:
    Actions(KWin::Stage &stage, NightLight &nightLight, KWin::TabBox &tabBox, Effects &effects, Accelerator &accelerator, Message &message, Desktops &desktops);
    ~Actions() override;
    RuleKeeper &rules() { return m_rules; }

    bool showingDesktop() const;
    void onMenu(const std::function<void(KWin::Window *, const QPoint &)> &open) { m_openMenu = open; }
    void onKeys(const std::function<void(KWin::Window &)> &ask) { m_askKeys = ask; }
    void onTablets(const std::function<QStringList(const QStringList &)> &move) { m_moveTablets = move; }

public Q_SLOTS:
    Q_NOREPLY void showDesktop(bool show);
    Q_NOREPLY void killWindow();
    int currentDesktop() const;
    bool setCurrentDesktop(int desktop);
    void nextDesktop();
    void previousDesktop();
    Q_NOREPLY void reconfigure();
    QVariantMap queryWindowInfo();
    QVariantMap getWindowInfo(const QString &uuid) const;
    QString activeOutputName() const;
    QString supportInformation() const;

Q_SIGNALS:
    void showingDesktopChanged(bool showing);
    void configReloaded();

private:
    void offer(const QString &effect, bool on);
    QAction *add(const QString &name, const QString &defaults, const QString &text, const std::function<void()> &run = {});
    void command(uint32_t command);
    void switchWindow(int x, int y);
    void moveWindowToDesktop(KWin::Window &window, int desktop, bool follow);
    void attention();
    void moveTablets();
    void pick(uint32_t cursor, const std::function<void(KWin::Window *)> &done);

    Desk &m_desk;
    Desktops &m_desktops;
    Effects &m_effects;
    Accelerator &m_accelerator;
    Message &m_message;
    RuleKeeper m_rules;
    QDBusServiceWatcher m_peeker;
    std::function<void(KWin::Window *)> m_picking;
    std::function<void(KWin::Window *, const QPoint &)> m_openMenu;
    std::function<void(KWin::Window &)> m_askKeys;
    std::function<QStringList(const QStringList &)> m_moveTablets;
    std::map<QByteArray, std::function<void()>> m_runs;
    std::multimap<QString, std::unique_ptr<QAction>> m_offered;
    KWin::TabBox &m_tabBox;
    KWin::Workspace m_workspace;
};
}
