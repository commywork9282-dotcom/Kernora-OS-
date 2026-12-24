// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "window.h"

#include <QActionGroup>
#include <QMenu>
#include <QPointer>

#include <functional>
#include <memory>

namespace desk
{
class Actions;
class Colours;
class Desk;
class Desktops;
class WindowKeys;

class WindowMenu final : public QObject
{
    Q_OBJECT

public:
    WindowMenu(Desk &desk, Desktops &desktops, Actions &actions, WindowKeys &keys);
    ~WindowMenu() override;

    void show(KWin::Window *window, const QPoint &at);

private:
    using Run = std::function<void(KWin::Window &)>;

    void close();
    void build();
    void prepare();
    void listDesktops();
    void listScreens(QActionGroup &group);
    QAction *add(QMenu &menu, const QString &text, const char *icon, const char *shortcut, const Run &run, bool checkable = false);
    void remind(bool fullScreen);
    void toggleLevel(KWin::Window &window, bool above);

    Desk &m_desk;
    Desktops &m_desktops;
    Actions &m_actions;
    WindowKeys &m_keys;
    QPointer<KWin::Window> m_window;
    std::shared_ptr<Colours> m_colours;
    std::unique_ptr<QMenu> m_menu;
    QMenu *m_more = nullptr;
    QMenu *m_places = nullptr;
    QMenu *m_screens = nullptr;
    QAction *m_maximise = nullptr;
    QAction *m_minimise = nullptr;
    QAction *m_close = nullptr;
    QAction *m_move = nullptr;
    QAction *m_resize = nullptr;
    QAction *m_above = nullptr;
    QAction *m_below = nullptr;
    QAction *m_fullScreen = nullptr;
    QAction *m_shade = nullptr;
    QAction *m_bare = nullptr;
    QAction *m_shortcut = nullptr;
};
}
