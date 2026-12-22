// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions.h"

#include <KConfigGroup>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QKeySequence>

#include <algorithm>
#include <limits>
#include <map>
#include <string_view>

namespace desk
{
namespace
{
constexpr uint32_t maximised = 2, fullscreen = 4, minimised = 16, demandsAttention = 8192;
constexpr uint32_t wheelUp = 1, wheelDown = 2, control = 2, meta = 8;
constexpr uint32_t raise = 1, lower = 2, above = 3, below = 4, nextScreen = 5, previousScreen = 6, focusPointer = 7, centerPointer = 8;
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
    {"Expose", "windowview", false},       {"Invert", "invert", true},       {"Edit Tiles", "tileseditor", false},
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

QString textOf(const Action &action)
{
    return action.translated ? ki18nd("kwin", action.text).toString() : QString::fromLatin1(action.text);
}
}

Actions::Actions(KWin::Stage &stage, NightLight &nightLight, KWin::TabBox &tabBox, Effects &effects, Accelerator &accelerator)
    : m_desk(stage.desk())
    , m_effects(effects)
    , m_accelerator(accelerator)
    , m_tabBox(tabBox)
    , m_workspace(stage)
{
    Desk &desk = m_desk;
    connect(&desk, &Desk::desktopShownChanged, this, &Actions::showDesktopChanged);
    const auto active = [this](auto run) {
        return [this, run] {
            if (auto *window = m_workspace.activeWindow(); window && !window->isSpecialWindow()) {
                run(*window);
            }
        };
    };
    const auto state = [this, &active](uint32_t flag) {
        return active([this, flag](KWin::Window &window) {
            m_desk.setState(window, flag, !(window.states() & flag));
        });
    };
    m_runs = {
        {"Window Close", active([this](KWin::Window &window) { m_desk.close(window); })},
        {"Window Maximize", state(maximised)},
        {"Window Minimize", state(minimised)},
        {"Window Raise", [this] { command(raise); }},
        {"Window Lower", [this] { command(lower); }},
        {"Window Fullscreen", state(fullscreen)},
        {"Window Above Other Windows", [this] { command(above); }},
        {"Window Below Other Windows", [this] { command(below); }},
        {"Window Quick Tile Left", [this] { m_workspace.slotWindowQuickTileLeft(); }},
        {"Window Quick Tile Right", [this] { m_workspace.slotWindowQuickTileRight(); }},
        {"Window Quick Tile Top", [this] { m_workspace.slotWindowQuickTileTop(); }},
        {"Window Quick Tile Bottom", [this] { m_workspace.slotWindowQuickTileBottom(); }},
        {"Window Quick Tile Top Left", active([this](KWin::Window &window) { m_desk.setTile(window, 3); })},
        {"Window Quick Tile Top Right", active([this](KWin::Window &window) { m_desk.setTile(window, 6); })},
        {"Window Quick Tile Bottom Left", active([this](KWin::Window &window) { m_desk.setTile(window, 9); })},
        {"Window Quick Tile Bottom Right", active([this](KWin::Window &window) { m_desk.setTile(window, 12); })},
        {"Show Desktop", [this] { showDesktop(!m_desk.desktopShown()); }},
        {"Switch Window Up", [this] { switchWindow(0, -1); }},
        {"Switch Window Down", [this] { switchWindow(0, 1); }},
        {"Switch Window Left", [this] { switchWindow(-1, 0); }},
        {"Switch Window Right", [this] { switchWindow(1, 0); }},
        {"Window to Next Screen", [this] { command(nextScreen); }},
        {"Window to Previous Screen", [this] { command(previousScreen); }},
        {"MoveMouseToFocus", [this] { command(focusPointer); }},
        {"MoveMouseToCenter", [this] { command(centerPointer); }},
        {"Activate Window Demanding Attention", [this] { attention(); }},
        {"Kill Window", [this] { killWindow(); }},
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
    };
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
        add(to, number <= 4 ? QStringLiteral("Ctrl+F%1").arg(number) : QString(), to);
        const QString with = QStringLiteral("Window to Desktop %1").arg(number);
        add(with, {}, with);
    }
    for (int number = 0; number < 8; ++number) {
        const QString to = QStringLiteral("Switch to Screen %1").arg(number);
        add(to, {}, to);
        add(QStringLiteral("Window to Screen %1").arg(number), {}, QStringLiteral("Move Window to Screen %1").arg(number));
    }
    connect(&effects, &Effects::loaded, this, &Actions::offer);
    for (const QString &effect : effects.loadedEffects()) {
        offer(effect, true);
    }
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
    m_effects.reconfigure();
    m_tabBox.reconfigure();
}

void Actions::showDesktop(bool show)
{
    m_desk.setDesktopShown(show);
}

void Actions::killWindow()
{
}

int Actions::currentDesktop() const
{
    return 1;
}

void Actions::command(uint32_t command)
{
    const auto *window = m_workspace.activeWindow();
    if (window || command == centerPointer) {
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
        if (window == active || !window->seen() || window->isSpecialWindow() || window->isMinimized()) {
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
