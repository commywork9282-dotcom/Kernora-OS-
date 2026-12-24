// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions.h"
#include "desktops.h"
#include "packing.h"
#include "tiles_editor.h"
#include "tilings.h"
#include "window_view.h"

#include <KConfigGroup>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QDBusConnection>
#include <QKeySequence>

#include <algorithm>
#include <limits>
#include <map>
#include <string_view>

namespace desk
{
namespace
{
constexpr uint32_t fullscreen = 4, minimised = 16, demandsAttention = 8192;
constexpr uint32_t wheelUp = 1, wheelDown = 2, control = 2, meta = 8;
constexpr uint32_t crosshairCursor = 8, pirateCursor = 35;
constexpr uint32_t raise = 1, lower = 2, above = 3, below = 4, nextScreen = 5, previousScreen = 6, focusPointer = 7, centerPointer = 8;
constexpr uint32_t leftScreen = 9, rightScreen = 10, upperScreen = 11, lowerScreen = 12, firstScreen = 32, switching = 64;
struct Action {
    const char *name;
    const char *keys;
    const char *text;
    bool translated = false;
};

constexpr Action actions[] = {
    {"Activate Window Demanding Attention", "Meta+Ctrl+A", "Activate Window Demanding Attention"},
    {"Cycle Overview", "", "Cycle through Overview and Grid View", true},
    {"Cycle Overview Opposite", "", "Cycle through Grid View and Overview", true},
    {"Decrease Opacity", "", "Decrease Opacity of Active Window by 5%"},
    {"Edit Tiles", "Meta+T", "Toggle Tiles Editor"},
    {"Expose", "Ctrl+F9", "Toggle Present Windows (Current desktop)"},
    {"ExposeAll", "Ctrl+F10; Launch (C)", "Toggle Present Windows (All desktops)"},
    {"ExposeClass", "Ctrl+F7", "Toggle Present Windows (Window class)"},
    {"ExposeClassCurrentDesktop", "", "Toggle Present Windows (Window class on current desktop)"},
    {"Grid View", "Meta+G", "Toggle Grid View", true},
    {"Increase Opacity", "", "Increase Opacity of Active Window by 5%"},
    {"Invert", "Meta+Ctrl+I", "Toggle Invert Effect"},
    {"Invert Screen Colors", "", "Invert Screen Colors"},
    {"InvertWindow", "Meta+Ctrl+U", "Toggle Invert Effect on Window"},
    {"Kill Window", "Meta+Ctrl+Esc", "Kill Window"},
    {"Move Tablet to Next Output", "", "Move the tablet to the next output"},
    {"MoveMouseToCenter", "Meta+F6", "Move Mouse to Center"},
    {"MoveMouseToFocus", "Meta+F5", "Move Mouse to Focus"},
    {"MoveZoomDown", "", "Move Zoomed Area Downwards"},
    {"MoveZoomLeft", "", "Move Zoomed Area to Left"},
    {"MoveZoomRight", "", "Move Zoomed Area to Right"},
    {"MoveZoomUp", "", "Move Zoomed Area Upwards"},
    {"Overview", "Meta+W", "Overview"},
    {"Setup Window Shortcut", "", "Setup Window Shortcut"},
    {"Show Desktop", "Meta+D", "Peek at Desktop"},
    {"Switch One Desktop Down", "Meta+Ctrl+Down", "Switch One Desktop Down"},
    {"Switch One Desktop Up", "Meta+Ctrl+Up", "Switch One Desktop Up"},
    {"Switch One Desktop to the Left", "Meta+Ctrl+Left", "Switch One Desktop to the Left"},
    {"Switch One Desktop to the Right", "Meta+Ctrl+Right", "Switch One Desktop to the Right"},
    {"Switch Window Down", "Meta+Alt+Down", "Switch to Window Below"},
    {"Switch Window Left", "Meta+Alt+Left", "Switch to Window to the Left"},
    {"Switch Window Right", "Meta+Alt+Right", "Switch to Window to the Right"},
    {"Switch Window Up", "Meta+Alt+Up", "Switch to Window Above"},
    {"Switch to Next Desktop", "", "Switch to Next Desktop"},
    {"Switch to Next Screen", "", "Switch to Next Screen"},
    {"Switch to Previous Desktop", "", "Switch to Previous Desktop"},
    {"Switch to Previous Screen", "", "Switch to Previous Screen"},
    {"Switch to Screen Above", "", "Switch to Screen Above"},
    {"Switch to Screen Below", "", "Switch to Screen Below"},
    {"Switch to Screen to the Left", "", "Switch to Screen to the Left"},
    {"Switch to Screen to the Right", "", "Switch to Screen to the Right"},
    {"Toggle Night Color", "", "Suspend/Resume Night Light"},
    {"Toggle Window Raise/Lower", "", "Toggle Window Raise/Lower"},
    {"Walk Through Windows", "Alt+Tab", "Walk Through Windows"},
    {"Walk Through Windows (Reverse)", "Alt+Shift+Tab", "Walk Through Windows (Reverse)"},
    {"Walk Through Windows Alternative", "", "Walk Through Windows Alternative"},
    {"Walk Through Windows Alternative (Reverse)", "", "Walk Through Windows Alternative (Reverse)"},
    {"Walk Through Windows of Current Application", "Alt+`", "Walk Through Windows of Current Application"},
    {"Walk Through Windows of Current Application (Reverse)", "Alt+~", "Walk Through Windows of Current Application (Reverse)"},
    {"Walk Through Windows of Current Application Alternative", "", "Walk Through Windows of Current Application Alternative"},
    {"Walk Through Windows of Current Application Alternative (Reverse)", "", "Walk Through Windows of Current Application Alternative (Reverse)"},
    {"Window Above Other Windows", "", "Keep Window Above Others"},
    {"Window Below Other Windows", "", "Keep Window Below Others"},
    {"Window Close", "Alt+F4", "Close Window"},
    {"Window Custom Quick Tile Bottom", "", "Custom Quick Tile Window to the Bottom"},
    {"Window Custom Quick Tile Left", "", "Custom Quick Tile Window to the Left"},
    {"Window Custom Quick Tile Right", "", "Custom Quick Tile Window to the Right"},
    {"Window Custom Quick Tile Top", "", "Custom Quick Tile Window to the Top"},
    {"Window Fullscreen", "", "Make Window Fullscreen"},
    {"Window Grow Horizontal", "", "Expand Window Horizontally"},
    {"Window Grow Vertical", "", "Expand Window Vertically"},
    {"Window Lower", "", "Lower Window"},
    {"Window Maximize", "Meta+PgUp", "Maximize Window"},
    {"Window Maximize Horizontal", "", "Maximize Window Horizontally"},
    {"Window Maximize Vertical", "", "Maximize Window Vertically"},
    {"Window Minimize", "Meta+PgDown", "Minimize Window"},
    {"Window Move", "", "Move Window"},
    {"Window Move Center", "", "Move Window to the Center"},
    {"Window No Border", "", "Toggle Window Titlebar and Frame"},
    {"Window On All Desktops", "", "Keep Window on All Desktops"},
    {"Window One Desktop Down", "Meta+Ctrl+Shift+Down", "Window One Desktop Down"},
    {"Window One Desktop Up", "Meta+Ctrl+Shift+Up", "Window One Desktop Up"},
    {"Window One Desktop to the Left", "Meta+Ctrl+Shift+Left", "Window One Desktop to the Left"},
    {"Window One Desktop to the Right", "Meta+Ctrl+Shift+Right", "Window One Desktop to the Right"},
    {"Window One Screen Down", "", "Move Window One Screen Down"},
    {"Window One Screen Up", "", "Move Window One Screen Up"},
    {"Window One Screen to the Left", "", "Move Window One Screen to the Left"},
    {"Window One Screen to the Right", "", "Move Window One Screen to the Right"},
    {"Window Operations Menu", "Alt+F3", "Window Operations Menu"},
    {"Window Pack Down", "", "Move Window Down"},
    {"Window Pack Left", "", "Move Window Left"},
    {"Window Pack Right", "", "Move Window Right"},
    {"Window Pack Up", "", "Move Window Up"},
    {"Window Quick Tile Bottom", "Meta+Down", "Quick Tile Window to the Bottom"},
    {"Window Quick Tile Bottom Left", "", "Quick Tile Window to the Bottom Left"},
    {"Window Quick Tile Bottom Right", "", "Quick Tile Window to the Bottom Right"},
    {"Window Quick Tile Left", "Meta+Left", "Quick Tile Window to the Left"},
    {"Window Quick Tile Right", "Meta+Right", "Quick Tile Window to the Right"},
    {"Window Quick Tile Top", "Meta+Up", "Quick Tile Window to the Top"},
    {"Window Quick Tile Top Left", "", "Quick Tile Window to the Top Left"},
    {"Window Quick Tile Top Right", "", "Quick Tile Window to the Top Right"},
    {"Window Raise", "", "Raise Window"},
    {"Window Resize", "", "Resize Window"},
    {"Window Shade", "", "Shade Window"},
    {"Window Shrink Horizontal", "", "Shrink Window Horizontally"},
    {"Window Shrink Vertical", "", "Shrink Window Vertically"},
    {"Window to Next Desktop", "", "Window to Next Desktop"},
    {"Window to Next Screen", "Meta+Shift+Right", "Move Window to Next Screen"},
    {"Window to Previous Desktop", "", "Window to Previous Desktop"},
    {"Window to Previous Screen", "Meta+Shift+Left", "Move Window to Previous Screen"},
    {"disableInputCapture", "Meta+Shift+Esc", "Disable Active Input Capture"},
    {"view_actual_size", "Meta+0", "Zoom to Actual Size"},
    {"view_zoom_in", "Meta++; Meta+=", "Zoom In"},
    {"view_zoom_out", "Meta+-", "Zoom Out"},
};

struct Owner {
    std::string_view prefix;
    const char *effect;
    bool live;
};

constexpr Owner owners[] = {
    {"Cycle Overview", "overview", false}, {"Grid View", "overview", false}, {"Overview", "overview", false},
    {"Expose", "windowview", true},        {"Invert", "invert", true},       {"Edit Tiles", "tileseditor", true},
    {"MoveMouse", "zoom", true},           {"MoveZoom", "zoom", true},       {"view_", "zoom", true},
};

const Owner *ownerOf(const Action &action)
{
    const auto owner = std::ranges::find_if(owners, [&](const Owner &each) {
        return std::string_view(action.name).starts_with(each.prefix);
    });
    return owner == std::end(owners) ? nullptr : &*owner;
}

bool enabled(const char *effect)
{
    return KConfigGroup(KSharedConfig::openConfig(QStringLiteral("kwinrc")), QStringLiteral("Plugins")).readEntry(QString::fromLatin1(effect) + QStringLiteral("Enabled"), true);
}

QVariantMap about(const KWin::Window &window, const QStringList &desktops)
{
    const QRectF place = window.frameGeometry();
    return {
        {QStringLiteral("resourceClass"), window.resourceClass()},
        {QStringLiteral("resourceName"), window.resourceName()},
        {QStringLiteral("desktopFile"), window.desktopFileName()},
        {QStringLiteral("role"), window.windowRole()},
        {QStringLiteral("caption"), window.caption()},
        {QStringLiteral("clientMachine"), window.clientMachine()},
        {QStringLiteral("localhost"), true},
        {QStringLiteral("type"), window.windowType()},
        {QStringLiteral("x"), place.x()},
        {QStringLiteral("y"), place.y()},
        {QStringLiteral("width"), place.width()},
        {QStringLiteral("height"), place.height()},
        {QStringLiteral("desktops"), desktops},
        {QStringLiteral("minimized"), window.isMinimized()},
        {QStringLiteral("shaded"), false},
        {QStringLiteral("fullscreen"), window.isFullScreen()},
        {QStringLiteral("keepAbove"), window.keepAbove()},
        {QStringLiteral("keepBelow"), window.keepBelow()},
        {QStringLiteral("noBorder"), window.noBorder()},
        {QStringLiteral("skipTaskbar"), window.skipTaskbar()},
        {QStringLiteral("skipPager"), window.skipTaskbar()},
        {QStringLiteral("skipSwitcher"), window.skipSwitcher()},
        {QStringLiteral("maximizeHorizontal"), window.maximizeMode() & 2},
        {QStringLiteral("maximizeVertical"), window.maximizeMode() & 1},
        {QStringLiteral("uuid"), window.internalId().toString()},
        {QStringLiteral("activities"), QStringList()},
        {QStringLiteral("layer"), window.layer()},
    };
}

QString textOf(const Action &action)
{
    return action.translated ? ki18nd("kwin", action.text).toString() : QString::fromLatin1(action.text);
}
}

Actions::Actions(KWin::Stage &stage, NightLight &nightLight, KWin::TabBox &tabBox, Effects &effects, Accelerator &accelerator, Message &message, Desktops &desktops)
    : m_desk(stage.desk())
    , m_desktops(desktops)
    , m_effects(effects)
    , m_accelerator(accelerator)
    , m_message(message)
    , m_peeker(QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
    , m_tabBox(tabBox)
    , m_workspace(stage)
{
    Desk &desk = m_desk;
    desk.reloadScreenEdges();
    connect(&desk, &Desk::ruleChanged, &m_rules, &RuleKeeper::change);
    connect(&desk, &Desk::desktopShownChanged, this, &Actions::showingDesktopChanged);
    connect(&desk, &Desk::windowPicked, this, [this](KWin::Window *window) {
        if (const auto done = std::exchange(m_picking, nullptr)) {
            done(window);
        }
    });
    connect(&m_peeker, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        showDesktop(false);
    });
    const auto active = [this](auto run) {
        return [this, run] {
            if (auto *window = m_workspace.activeWindow(); window && !window->isLayer() && !window->isSpecialWindow()) {
                run(*window);
            }
        };
    };
    const auto state = [this, &active](uint32_t flag) {
        return active([this, flag](KWin::Window &window) {
            m_desk.setState(window, flag, !(window.states() & flag));
        });
    };
    const auto filled = [this, &active](int part) {
        return active([this, part](KWin::Window &window) {
            constexpr int along = 1, across = 2, whole = along | across;
            if (window.isMaximizable()) {
                const int now = window.maximizeMode();
                const int next = part != whole ? now ^ part : now == whole ? 0 : whole;
                window.setMaximize(next & along, next & across);
            }
            m_desk.activate(window);
        });
    };
    const auto packed = [this, active](QRectF (*place)(const QRectF &, const Surroundings &), bool (KWin::Window::*allowed)() const) {
        return active([this, place, allowed](KWin::Window &window) {
            const KWin::Output *output = window.output();
            if (!output || !(window.*allowed)() || window.isMaximized() || window.isFullScreen()) {
                return;
            }
            Surroundings around{m_desk.roomOf(output->number()), {}};
            for (const KWin::Window *other : m_desk.stack()) {
                if (other != &window && other->seen() && !other->isDeleted() && !other->isMinimized() && !other->isDesktop()
                    && other->isOnDesktop(m_desktops.desktopItem(m_desktops.current()))) {
                    around.others.append(other->frameGeometry());
                }
            }
            window.setFrameGeometry(place(window.frameGeometry(), around));
        });
    };
    const auto tiled = [&active](Qt::Edge edge) {
        return active([edge](KWin::Window &window) {
            if (Tilings *tilings = Tilings::get(); tilings && !window.isAppletPopup()) {
                tilings->step(window, edge);
            }
        });
    };
    m_runs = {
        {"Window Close", active([this](KWin::Window &window) { m_desk.close(window); })},
        {"Window Maximize", filled(3)},
        {"Window Maximize Vertical", filled(1)},
        {"Window Maximize Horizontal", filled(2)},
        {"Window Minimize", state(minimised)},
        {"Increase Opacity", active([](KWin::Window &window) { window.setOpacity(std::min(window.opacity() + 0.05, 1.0)); })},
        {"Decrease Opacity", active([](KWin::Window &window) { window.setOpacity(std::max(window.opacity() - 0.05, 0.05)); })},
        {"Window Raise", [this] { command(raise); }},
        {"Window Lower", [this] { command(lower); }},
        {"Window Fullscreen", state(fullscreen)},
        {"Window Above Other Windows", [this] { command(above); }},
        {"Window Below Other Windows", [this] { command(below); }},
        {"Window Quick Tile Left", [this] { m_workspace.slotWindowQuickTileLeft(); }},
        {"Window Quick Tile Right", [this] { m_workspace.slotWindowQuickTileRight(); }},
        {"Window Quick Tile Top", [this] { m_workspace.slotWindowQuickTileTop(); }},
        {"Window Quick Tile Bottom", [this] { m_workspace.slotWindowQuickTileBottom(); }},
        {"Window Quick Tile Top Left", [this] { m_workspace.slotWindowQuickTileTopLeft(); }},
        {"Window Quick Tile Top Right", [this] { m_workspace.slotWindowQuickTileTopRight(); }},
        {"Window Quick Tile Bottom Left", [this] { m_workspace.slotWindowQuickTileBottomLeft(); }},
        {"Window Quick Tile Bottom Right", [this] { m_workspace.slotWindowQuickTileBottomRight(); }},
        {"Window Custom Quick Tile Left", tiled(Qt::LeftEdge)},
        {"Window Custom Quick Tile Right", tiled(Qt::RightEdge)},
        {"Window Custom Quick Tile Top", tiled(Qt::TopEdge)},
        {"Window Custom Quick Tile Bottom", tiled(Qt::BottomEdge)},
        {"Window Move", active([this](KWin::Window &window) { m_desk.take(window, false); })},
        {"Window Resize", active([this](KWin::Window &window) { m_desk.take(window, true); })},
        {"Window No Border", active([](KWin::Window &window) { window.setNoBorder(!window.noBorder()); })},
        {"Window Operations Menu", active([this](KWin::Window &window) {
             if (m_openMenu) {
                 m_openMenu(&window, window.clientGeometry().topLeft().toPoint());
             }
         })},
        {"Window Move Center", packed(Packing::centred, &KWin::Window::isMovable)},
        {"Window Pack Left", packed(Packing::pushedLeft, &KWin::Window::isMovable)},
        {"Window Pack Right", packed(Packing::pushedRight, &KWin::Window::isMovable)},
        {"Window Pack Up", packed(Packing::pushedUp, &KWin::Window::isMovable)},
        {"Window Pack Down", packed(Packing::pushedDown, &KWin::Window::isMovable)},
        {"Window Grow Horizontal", packed(Packing::grownAcross, &KWin::Window::isResizable)},
        {"Window Grow Vertical", packed(Packing::grownAlong, &KWin::Window::isResizable)},
        {"Window Shrink Horizontal", packed(Packing::shrunkAcross, &KWin::Window::isResizable)},
        {"Window Shrink Vertical", packed(Packing::shrunkAlong, &KWin::Window::isResizable)},
        {"Show Desktop", [this] { showDesktop(!m_desk.desktopShown()); }},
        {"Switch to Next Desktop", [this] { nextDesktop(); }},
        {"Switch to Previous Desktop", [this] { previousDesktop(); }},
        {"Window to Next Desktop", active([this](KWin::Window &window) {
            moveWindowToDesktop(window, m_desktops.neighbor(currentDesktop() - 1, 1, true), true);
        })},
        {"Window to Previous Desktop", active([this](KWin::Window &window) {
            moveWindowToDesktop(window, m_desktops.neighbor(currentDesktop() - 1, -1, true), true);
        })},
        {"Window On All Desktops", active([this](KWin::Window &window) {
            const bool onAll = m_desk.windowDesktops(window.number()).isEmpty();
            m_desk.setWindowDesktops(window.number(), onAll ? QStringList{m_desktops.current()} : QStringList{});
        })},
        {"Switch Window Up", [this] { switchWindow(0, -1); }},
        {"Switch Window Down", [this] { switchWindow(0, 1); }},
        {"Switch Window Left", [this] { switchWindow(-1, 0); }},
        {"Switch Window Right", [this] { switchWindow(1, 0); }},
        {"Window to Next Screen", [this] { command(nextScreen); }},
        {"Window to Previous Screen", [this] { command(previousScreen); }},
        {"Window One Screen to the Left", [this] { command(leftScreen); }},
        {"Window One Screen to the Right", [this] { command(rightScreen); }},
        {"Window One Screen Up", [this] { command(upperScreen); }},
        {"Window One Screen Down", [this] { command(lowerScreen); }},
        {"Switch to Next Screen", [this] { command(switching + nextScreen); }},
        {"Switch to Previous Screen", [this] { command(switching + previousScreen); }},
        {"Switch to Screen to the Left", [this] { command(switching + leftScreen); }},
        {"Switch to Screen to the Right", [this] { command(switching + rightScreen); }},
        {"Switch to Screen Above", [this] { command(switching + upperScreen); }},
        {"Switch to Screen Below", [this] { command(switching + lowerScreen); }},
        {"MoveMouseToFocus", [this] { command(focusPointer); }},
        {"MoveMouseToCenter", [this] { command(centerPointer); }},
        {"Activate Window Demanding Attention", [this] { attention(); }},
        {"Kill Window", [this] { killWindow(); }},
        {"Move Tablet to Next Output", [this] { moveTablets(); }},
        {"Setup Window Shortcut", active([this](KWin::Window &window) { m_askKeys(window); })},
        {"Toggle Night Color", [&nightLight] { nightLight.toggle(); }},
        {"Invert", [&effects] { effects.invert(); }},
        {"Invert Screen Colors", [&effects] { effects.invert(); }},
        {"InvertWindow", [this, &effects] {
             if (const auto *window = m_workspace.activeWindow()) {
                 effects.invert(*window);
             }
         }},
        {"view_zoom_in", [&effects] { effects.zoomIn(); }},
        {"view_zoom_out", [&effects] { effects.zoomOut(); }},
        {"view_actual_size", [&effects] { effects.actualSize(); }},
        {"MoveZoomLeft", [&effects] { effects.moveZoom(-1, 0); }},
        {"MoveZoomRight", [&effects] { effects.moveZoom(1, 0); }},
        {"MoveZoomUp", [&effects] { effects.moveZoom(0, -1); }},
        {"MoveZoomDown", [&effects] { effects.moveZoom(0, 1); }},
        {"Edit Tiles", [&effects] { effects.tilesEditor()->toggle(); }},
        {"Expose", [&effects] { effects.windowView()->toggle(KWin::WindowView::ModeCurrentDesktop); }},
        {"ExposeAll", [&effects] { effects.windowView()->toggle(KWin::WindowView::ModeAllDesktops); }},
        {"ExposeClass", [&effects] { effects.windowView()->toggle(KWin::WindowView::ModeWindowClass); }},
        {"ExposeClassCurrentDesktop", [&effects] { effects.windowView()->toggle(KWin::WindowView::ModeWindowClassCurrentDesktop); }},
    };
    struct Direction {
        int x;
        int y;
        const char *name;
    };
    constexpr Direction directions[] = {{-1, 0, "to the Left"}, {1, 0, "to the Right"}, {0, -1, "Up"}, {0, 1, "Down"}};
    for (const auto &[x, y, name] : directions) {
        m_runs.emplace(QByteArray("Switch One Desktop ") + name, [this, x, y] {
            m_desktops.setCurrent(m_desktops.idAt(m_desktops.adjacent(x, y)));
        });
        m_runs.emplace(QByteArray("Window One Desktop ") + name, active([this, x, y](KWin::Window &window) {
            moveWindowToDesktop(window, m_desktops.adjacent(x, y), true);
        }));
    }
    const std::map<QByteArray, KWin::TabBox::Mode> walks{
        {"Walk Through Windows", KWin::TabBox::Windows},
        {"Walk Through Windows Alternative", KWin::TabBox::WindowsAlternative},
        {"Walk Through Windows of Current Application", KWin::TabBox::Application},
        {"Walk Through Windows of Current Application Alternative", KWin::TabBox::ApplicationAlternative},
    };
    for (const Action &entry : actions) {
        if (const Owner *owner = ownerOf(entry); owner && (owner->live || !enabled(owner->effect))) {
            continue;
        }
        const auto run = m_runs.find(entry.name);
        QAction *action = add(QString::fromLatin1(entry.name), QString::fromLatin1(entry.keys), textOf(entry), run == m_runs.end() ? std::function<void()>() : run->second);
        QByteArray name(entry.name);
        const bool back = name.endsWith(" (Reverse)");
        name.chop(back ? 10 : 0);
        if (const auto walk = walks.find(name); walk != walks.end()) {
            tabBox.bind(walk->second, !back, action);
        }
    }
    for (int number = 1; number <= 20; ++number) {
        const QString to = QStringLiteral("Switch to Desktop %1").arg(number);
        add(to, number <= 4 ? QStringLiteral("Ctrl+F%1").arg(number) : QString(), to, [this, number] { setCurrentDesktop(number); });
        const QString with = QStringLiteral("Window to Desktop %1").arg(number);
        add(with, {}, with, active([this, number](KWin::Window &window) { moveWindowToDesktop(window, number - 1, false); }));
    }
    for (int number = 0; number < 8; ++number) {
        const QString to = QStringLiteral("Switch to Screen %1").arg(number);
        add(to, {}, to, [this, number] { command(switching + firstScreen + number); });
        add(QStringLiteral("Window to Screen %1").arg(number), {}, QStringLiteral("Move Window to Screen %1").arg(number), [this, number] { command(firstScreen + number); });
    }
    connect(&effects, &Effects::loaded, this, &Actions::offer);
    for (const QString &effect : effects.loadedEffects()) {
        offer(effect, true);
    }
    KWin::Workspace::setRunner([this](const QByteArray &name) {
        const auto run = m_runs.find(name);
        if (run != m_runs.end()) {
            run->second();
        }
    });
}

Actions::~Actions()
{
    KWin::Workspace::setRunner({});
}

void Actions::offer(const QString &effect, bool on)
{
    if (effect == QStringLiteral("zoom")) {
        if (on) {
            m_accelerator.grabWheel(wheelUp, control | meta, m_runs.at("view_zoom_in"));
            m_accelerator.grabWheel(wheelDown, control | meta, m_runs.at("view_zoom_out"));
        } else {
            m_accelerator.dropWheel(wheelUp, control | meta);
            m_accelerator.dropWheel(wheelDown, control | meta);
        }
    }
    if (!on) {
        m_offered.erase(effect);
        return;
    }
    for (const Action &entry : actions) {
        const Owner *owner = ownerOf(entry);
        if (owner && owner->live && effect == QLatin1String(owner->effect)) {
            m_offered.emplace(effect, add(QString::fromLatin1(entry.name), QString::fromLatin1(entry.keys), textOf(entry), m_runs.at(entry.name)));
        }
    }
}

QAction *Actions::add(const QString &name, const QString &defaults, const QString &text, const std::function<void()> &run)
{
    auto *action = new QAction(text, this);
    action->setObjectName(name);
    action->setProperty("componentName", QStringLiteral("kwin"));
    action->setProperty("componentDisplayName", QStringLiteral("KWin"));
    if (run) {
        connect(action, &QAction::triggered, this, run);
    }
    const auto keys = defaults.isEmpty() ? QList<QKeySequence>() : QKeySequence::listFromString(defaults);
    KGlobalAccel::setGlobalShortcut(action, keys);
    return action;
}

void Actions::reconfigure()
{
    m_rules.save();
    m_desk.reloadScreenEdges();
    m_effects.reconfigure();
    m_tabBox.reconfigure();
    Q_EMIT configReloaded();
}

bool Actions::showingDesktop() const
{
    return m_desk.desktopShown();
}

void Actions::showDesktop(bool show)
{
    m_desk.setDesktopShown(show);
    m_peeker.setWatchedServices(show && calledFromDBus() ? QStringList{message().service()} : QStringList());
}

void Actions::pick(uint32_t cursor, const std::function<void(KWin::Window *)> &done)
{
    if (m_picking) {
        done(nullptr);
        return;
    }
    m_picking = done;
    m_desk.pickWindow(cursor);
}

void Actions::killWindow()
{
    if (m_picking) {
        return;
    }
    m_message.show(ki18nd("kwin", "Select window to force close with left click or enter.\nEscape or right click to cancel.").toString(), QStringLiteral("window-close"));
    pick(pirateCursor, [this](KWin::Window *window) {
        m_message.hide();
        if (window) {
            m_desk.kill(*window);
        }
    });
}

void Actions::moveTablets()
{
    QStringList outputs;
    for (const auto *output : m_workspace.screens()) {
        outputs << output->connector();
    }
    if (outputs.isEmpty() || !m_moveTablets) {
        return;
    }
    const QStringList moved = m_moveTablets(outputs);
    m_message.show(moved.size() == 1 ? ki18nd("kwin", "Tablet moved to %1").subs(moved.first()).toString() : ki18nd("kwin", "Tablets switched outputs").toString(),
                   QStringLiteral("input-tablet"), 5000);
}

QVariantMap Actions::queryWindowInfo()
{
    if (!calledFromDBus()) {
        return {};
    }
    setDelayedReply(true);
    pick(crosshairCursor, [this, request = message(), bus = connection()](KWin::Window *window) {
        if (!window) {
            bus.send(request.createErrorReply(QStringLiteral("org.kde.KWin.Error.UserCancel"), QStringLiteral("User cancelled the query")));
        } else if (window->isUnmanaged()) {
            bus.send(request.createErrorReply(QStringLiteral("org.kde.KWin.Error.InvalidWindow"), QStringLiteral("Tried to query information about an unmanaged window")));
        } else {
            bus.send(request.createReply(about(*window, m_desk.windowDesktops(window->number()))));
        }
    });
    return {};
}

QVariantMap Actions::getWindowInfo(const QString &uuid) const
{
    const auto *window = KWin::findWindow(QUuid::fromString(uuid));
    return window ? about(*window, m_desk.windowDesktops(window->number())) : QVariantMap();
}

QString Actions::activeOutputName() const
{
    const auto *output = m_workspace.activeScreen();
    return output ? output->connector() : QString();
}

QString Actions::supportInformation() const
{
    QString text = QStringLiteral("KEngine, KDP Bridge\n\nScreens\n");
    for (const auto *output : m_workspace.screens()) {
        const QRectF place = output->geometry();
        text += QStringLiteral("%1: %2x%3 at %4,%5, scale %6\n").arg(output->connector()).arg(place.width()).arg(place.height()).arg(place.x()).arg(place.y()).arg(output->devicePixelRatio());
    }
    return text + QStringLiteral("\nEffects\n") + m_effects.loadedEffects().join(QLatin1Char('\n')) + QLatin1Char('\n');
}

int Actions::currentDesktop() const
{
    return m_desktops.indexOf(m_desktops.current()) + 1;
}

bool Actions::setCurrentDesktop(int desktop)
{
    if (desktop < 1 || desktop > static_cast<int>(m_desktops.count())) {
        return false;
    }
    m_desktops.setCurrent(m_desktops.idAt(desktop - 1));
    return true;
}

void Actions::nextDesktop()
{
    setCurrentDesktop(m_desktops.neighbor(currentDesktop() - 1, 1) + 1);
}

void Actions::previousDesktop()
{
    setCurrentDesktop(m_desktops.neighbor(currentDesktop() - 1, -1) + 1);
}

void Actions::moveWindowToDesktop(KWin::Window &window, int desktop, bool follow)
{
    const QString id = m_desktops.idAt(desktop);
    if (id.isEmpty() || (follow && id == m_desktops.current())) {
        return;
    }
    if (follow) {
        kdp::desk::carry(m_desk.channel(), m_desk.id(), window.number(), id.toStdString());
        m_desk.flushLater();
    } else {
        m_desk.setWindowDesktops(window.number(), {id});
    }
}

void Actions::command(uint32_t command)
{
    const auto *window = m_workspace.activeWindow();
    if (window || command == centerPointer || command >= switching) {
        kdp::desk::shortcut_window_command(m_desk.channel(), m_desk.id(), window ? window->number() : 0, command);
        m_desk.flushLater();
    }
}

void Actions::switchWindow(int x, int y)
{
    const auto *active = m_workspace.activeWindow();
    if (!active) {
        return;
    }
    const auto center = active->frameGeometry().center();
    KWin::Window *nearest = nullptr;
    qreal best = std::numeric_limits<qreal>::infinity();
    const auto windows = m_desk.stack();
    for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
        auto *window = *it;
        if (window == active || !window->seen() || window->isLayer() || window->isSpecialWindow() || window->isMinimized()) {
            continue;
        }
        const auto ids = m_desk.windowDesktops(window->number());
        if (!ids.isEmpty() && !ids.contains(m_desktops.current())) {
            continue;
        }
        const auto offset = window->frameGeometry().center() - center;
        const qreal forward = offset.x() * x + offset.y() * y;
        const qreal across = offset.x() * y + offset.y() * x;
        if (forward > 0) {
            const qreal distance = forward + across * across / forward;
            if (distance < best) {
                nearest = window;
                best = distance;
            }
        }
    }
    if (nearest) {
        m_desk.activate(*nearest);
    }
}

void Actions::attention()
{
    const auto windows = m_desk.stack();
    for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
        if ((*it)->states() & demandsAttention) {
            m_desk.activate(**it);
            break;
        }
    }
}
}
