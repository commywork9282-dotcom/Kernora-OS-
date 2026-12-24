// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_menu.h"

#include "actions.h"
#include "colours.h"
#include "desktops.h"
#include "stage.h"
#include "window_keys.h"

#include <KAuthorized>
#include <KConfigGroup>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QIcon>
#include <QProcess>

namespace desk
{
namespace
{
constexpr uint mostDesktops = 20;

QString said(const char *text)
{
    return ki18nd("kwin", text).toString();
}

QString plain(QString name)
{
    return name.replace(QLatin1Char('&'), QStringLiteral("&&"));
}
}

WindowMenu::WindowMenu(Desk &desk, Desktops &desktops, Actions &actions, WindowKeys &keys)
    : m_desk(desk)
    , m_desktops(desktops)
    , m_actions(actions)
    , m_keys(keys)
{
    connect(&desk, &Desk::windowRemoved, this, [this](const KWin::Window *window) {
        if (window == m_window) {
            close();
        }
    });
    connect(&desk, &Desk::virtualDesktopChanged, this, &WindowMenu::close);
    connect(&desk, &Desk::activeChanged, this, [this] {
        if (m_window && !m_window->isActive()) {
            close();
        }
    }, Qt::QueuedConnection);
}

WindowMenu::~WindowMenu() = default;

void WindowMenu::close()
{
    if (m_menu) {
        m_menu->close();
    }
}

void WindowMenu::show(KWin::Window *window, const QPoint &at)
{
    if (!window || window->isDesktop() || window->isDock() || (m_menu && m_menu->isVisible()) || !KAuthorized::authorizeAction(QStringLiteral("kwin_rmb"))) {
        return;
    }
    m_window = window;
    build();
    prepare();
    m_menu->popup(at);
}

QAction *WindowMenu::add(QMenu &menu, const QString &text, const char *icon, const char *shortcut, const Run &run, bool checkable)
{
    QAction *action = menu.addAction(text);
    if (icon) {
        action->setIcon(QIcon::fromTheme(QString::fromLatin1(icon)));
    }
    if (auto *known = shortcut ? m_actions.findChild<QAction *>(QString::fromLatin1(shortcut)) : nullptr) {
        if (const QList<QKeySequence> keys = KGlobalAccel::self()->shortcut(known); !keys.isEmpty()) {
            action->setShortcut(keys.first());
        }
    }
    action->setCheckable(checkable);
    connect(action, &QAction::triggered, this, [this, run] {
        QMetaObject::invokeMethod(
            this,
            [window = m_window, run] {
                if (window && !window->isDeleted()) {
                    run(*window);
                }
            },
            Qt::QueuedConnection);
    });
    return action;
}

void WindowMenu::build()
{
    if (m_menu) {
        return;
    }
    m_menu = std::make_unique<QMenu>();
    m_more = new QMenu(m_menu.get());
    m_move = add(*m_more, said("&Move"), "transform-move", "Window Move", [this](KWin::Window &window) { m_desk.take(window, false); });
    m_resize = add(*m_more, said("&Resize"), "transform-scale", "Window Resize", [this](KWin::Window &window) { m_desk.take(window, true); });
    m_above = add(*m_more, said("Keep &Above Others"), "window-keep-above", "Window Above Other Windows", [this](KWin::Window &window) { toggleLevel(window, true); }, true);
    m_below = add(*m_more, said("Keep &Below Others"), "window-keep-below", "Window Below Other Windows", [this](KWin::Window &window) { toggleLevel(window, false); }, true);
    m_fullScreen = add(*m_more, said("&Fullscreen"), "view-fullscreen", "Window Fullscreen", [this](KWin::Window &window) {
        if (!window.isFullScreen()) {
            remind(true);
        }
        window.setFullScreen(!window.isFullScreen());
    }, true);
    m_shade = add(*m_more, said("&Shade"), "window-shade", "Window Shade", [](KWin::Window &) {}, true);
    m_bare = add(*m_more, said("&No Titlebar and Frame"), "edit-none-border", "Window No Border", [this](KWin::Window &window) {
        if (!window.noBorder()) {
            remind(false);
        }
        window.setNoBorder(!window.noBorder());
    }, true);
    m_more->addSeparator();
    m_shortcut = add(*m_more, said("Set Window Short&cut\u2026"), "configure-shortcuts", "Setup Window Shortcut", [this](KWin::Window &window) { m_keys.ask(window); });
    const auto rules = [this](const QStringList &more) {
        return [this, more](KWin::Window &window) {
            m_actions.rules().save();
            QProcess::startDetached(QStringLiteral("kcmshell6"),
                                    QStringList{QStringLiteral("kcm_kwinrules"), QStringLiteral("--args"), (QStringList{QStringLiteral("uuid=") + window.internalId().toString()} + more).join(QLatin1Char(' '))});
        };
    };
    add(*m_more, said("Configure Special &Window Settings\u2026"), "preferences-system-windows-actions", nullptr, rules({}));
    add(*m_more, said("Configure S&pecial Application Settings\u2026"), "preferences-system-windows-actions", nullptr, rules({QStringLiteral("whole-app")}));

    m_maximise = add(*m_menu, said("Ma&ximize"), "window-maximize", "Window Maximize", [this](KWin::Window &window) {
        window.setMaximize(!window.isMaximized(), !window.isMaximized());
        m_desk.activate(window);
    }, true);
    m_minimise = add(*m_menu, said("Mi&nimize"), "window-minimize", "Window Minimize", [](KWin::Window &window) { window.setMinimized(true); });
    QAction *more = m_menu->addMenu(m_more);
    more->setText(said("&More Actions"));
    more->setIcon(QIcon::fromTheme(QStringLiteral("overflow-menu")));
    m_menu->addSeparator();
    m_close = add(*m_menu, said("&Close"), "window-close", "Window Close", [](KWin::Window &window) { window.closeWindow(); });
}

void WindowMenu::prepare()
{
    const KWin::Window &window = *m_window;
    if (m_desktops.count() == 1) {
        delete m_places;
        m_places = nullptr;
    } else if (!m_places) {
        m_places = new QMenu(m_menu.get());
        connect(m_places, &QMenu::aboutToShow, this, &WindowMenu::listDesktops);
        QAction *action = m_places->menuAction();
        m_menu->insertAction(m_maximise, action);
        action->setText(said("&Desktops"));
        action->setIcon(QIcon::fromTheme(QStringLiteral("virtual-desktops")));
    }
    if (KWin::Stage::get()->outputs().size() < 2 || !window.isMovableAcrossScreens()) {
        delete m_screens;
        m_screens = nullptr;
    } else if (!m_screens) {
        m_screens = new QMenu(m_menu.get());
        connect(m_screens, &QMenu::aboutToShow, this, [this, group = new QActionGroup(m_screens)] { listScreens(*group); });
        QAction *action = m_screens->menuAction();
        m_menu->insertAction(m_minimise, action);
        action->setText(said("Move to &Screen"));
        action->setIcon(QIcon::fromTheme(QStringLiteral("computer")));
    }
    m_colours = Colours::of(window.colours());
    for (QMenu *menu : {m_menu.get(), m_more, m_places, m_screens}) {
        if (menu) {
            menu->setPalette(m_colours->palette());
        }
    }
    m_resize->setEnabled(window.isResizable());
    m_move->setEnabled(window.isMovableAcrossScreens());
    m_maximise->setEnabled(window.isMaximizable());
    m_maximise->setChecked(window.isMaximized());
    m_shade->setEnabled(false);
    m_above->setChecked(window.keepAbove());
    m_below->setChecked(window.keepBelow());
    m_fullScreen->setEnabled(window.isFullScreenable());
    m_fullScreen->setChecked(window.isFullScreen());
    m_bare->setEnabled(window.mayBeBare());
    m_bare->setChecked(window.noBorder());
    m_shortcut->setEnabled(!window.keysFixed() || window.givenKeys().isEmpty());
    m_minimise->setEnabled(window.isMinimizable());
    m_close->setEnabled(window.isCloseable());
}

void WindowMenu::listDesktops()
{
    m_places->clear();
    if (!m_window) {
        return;
    }
    const uint32_t number = m_window->number();
    const QStringList on = m_desk.windowDesktops(number);
    const auto send = [this](const QStringList &ids) {
        return [this, ids](KWin::Window &window) {
            m_desk.setWindowDesktops(window.number(), ids);
        };
    };
    add(*m_places, said("&All Desktops"), nullptr, nullptr, send(on.isEmpty() ? QStringList{m_desktops.current()} : QStringList{}), true)->setChecked(on.isEmpty());
    m_places->addSeparator();
    const DesktopList desktops = m_desktops.desktops();
    for (const DesktopData &desktop : desktops) {
        QStringList next = on;
        if (!next.removeOne(desktop.id)) {
            next.append(desktop.id);
        }
        add(*m_places, plain(desktop.name), nullptr, nullptr, send(next), true)->setChecked(on.contains(desktop.id));
    }
    m_places->addSeparator();
    for (const DesktopData &desktop : desktops) {
        add(*m_places, ki18nd("kwin", "Move to %1").subs(desktop.name).toString(), nullptr, nullptr, send({desktop.id}));
    }
    m_places->addSeparator();
    const auto create = [this](const QStringList &others) {
        return [this, others](KWin::Window &window) {
            const uint place = m_desktops.count();
            m_desktops.createDesktop(place, {});
            if (const QString id = m_desktops.idAt(static_cast<int>(place)); !id.isEmpty()) {
                m_desk.setWindowDesktops(window.number(), others + QStringList{id});
            }
        };
    };
    const bool room = m_desktops.count() < mostDesktops;
    add(*m_places, ki18ndc("kwin", "Create a new desktop and add the window to that desktop", "Add to &New Desktop").toString(), nullptr, nullptr, create(on))->setEnabled(room);
    add(*m_places, ki18ndc("kwin", "Create a new desktop and move the window to that desktop", "Move to New Desktop").toString(), nullptr, nullptr, create({}))->setEnabled(room);
}

void WindowMenu::listScreens(QActionGroup &group)
{
    m_screens->clear();
    if (!m_window) {
        return;
    }
    int number = 0;
    for (KWin::Output *output : KWin::Stage::get()->outputs()) {
        const QString name = ki18ndc("kwin", "@item:inmenu List of all Screens to send a window to. First argument is a number, second the output identifier. E.g. Screen 1 (HDMI1)", "Screen &%1 (%2)")
                                 .subs(++number)
                                 .subs(output->connector())
                                 .toString();
        QAction *action = add(*m_screens, name, nullptr, nullptr, [output = QPointer(output)](KWin::Window &window) {
            if (output) {
                KWin::Stage::get()->send(window, *output);
            }
        }, true);
        action->setChecked(output == m_window->output());
        group.addAction(action);
    }
}

void WindowMenu::toggleLevel(KWin::Window &window, bool above)
{
    const bool was = above ? window.keepAbove() : window.keepBelow();
    above ? window.setKeepAbove(!was) : window.setKeepBelow(!was);
}

void WindowMenu::remind(bool fullScreen)
{
    const KConfigGroup said(KSharedConfig::openConfig(QStringLiteral("kwin_dialogsrc")), QStringLiteral("Notification Messages"));
    if (!said.readEntry("altf3warning", true)) {
        return;
    }
    const auto *menu = m_actions.findChild<QAction *>(QStringLiteral("Window Operations Menu"));
    const QList<QKeySequence> keys = menu ? KGlobalAccel::self()->shortcut(menu) : QList<QKeySequence>();
    const QString name = QStringLiteral("%1 (%2)").arg(menu ? menu->text() : QString(), keys.isEmpty() ? QString() : keys.first().toString(QKeySequence::NativeText));
    const KLocalizedString bare = ki18nd("kwin",
                                         "You have selected to show a window without its border.\n"
                                         "Without the border, you will not be able to enable the border "
                                         "again using the mouse: use the window operations menu instead, "
                                         "activated using the %1 keyboard shortcut.");
    const KLocalizedString full = ki18nd("kwin",
                                "You have selected to show a window in fullscreen mode.\n"
                                "If the application itself does not have an option to turn the fullscreen "
                                "mode off you will not be able to disable it "
                                "again using the mouse: use the window operations menu instead, "
                                "activated using the %1 keyboard shortcut.");
    const QString text = (fullScreen ? full : bare).subs(name).toString();
    QProcess::startDetached(QStringLiteral("kdialog"), {QStringLiteral("--msgbox"), text, QStringLiteral("--dontagain"), QStringLiteral("kwin_dialogsrc:altf3warning")});
}
}
