// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "switcher.h"
#include "screen_edges.h"

#include "desk.h"
#include "virtualdesktop.h"

#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace KWin
{
namespace
{
constexpr int notch = 120;
constexpr int replayTime = 50;
TabBox *theBox = nullptr;

Window *modalOf(const QList<Window *> &all, Window *window, bool itself, int depth = 0)
{
    if (depth < 16) {
        for (Window *child : all) {
            if (child != window && child->transientFor() == window) {
                if (Window *found = modalOf(all, child, true, depth + 1)) {
                    return found;
                }
            }
        }
    }
    return itself && window->isModal() ? window : nullptr;
}
}

SwitcherModel::SwitcherModel(TabBox &box)
    : m_box(box)
{
}

QVariant SwitcherModel::data(const QModelIndex &index, int role) const
{
    const Window *window = index.isValid() ? m_windows.value(index.row()).data() : nullptr;
    if (!window) {
        return {};
    }
    switch (role) {
    case Qt::DisplayRole:
    case CaptionRole:
        return window->isDesktop() ? i18nc("Special entry in alt+tab list for minimizing all windows", "Show Desktop") : window->caption();
    case DesktopNameRole:
        if (const auto *manager = Stage::get()->desk().desktopManager()) {
            const QStringList on = Stage::get()->desk().windowDesktops(window->number());
            const VirtualDesktop *desktop = manager->desktopItem(on.isEmpty() ? manager->current() : on.last());
            return desktop ? desktop->name() : QString();
        }
        return QString();
    case WindowIdRole:
        return window->internalId();
    case MinimizedRole:
        return window->isMinimized();
    case CloseableRole:
        return window->isCloseable();
    case IconRole:
        return window->isDesktop() ? QIcon::fromTheme(QStringLiteral("user-desktop")) : window->icon();
    default:
        return {};
    }
}

int SwitcherModel::columnCount(const QModelIndex &) const
{
    return 1;
}

int SwitcherModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_windows.size());
}

QModelIndex SwitcherModel::parent(const QModelIndex &) const
{
    return {};
}

QModelIndex SwitcherModel::index(int row, int column, const QModelIndex &parent) const
{
    return row < 0 || row >= m_windows.size() || column != 0 || parent.isValid() ? QModelIndex() : createIndex(row, 0);
}

QHash<int, QByteArray> SwitcherModel::roleNames() const
{
    return {
        {CaptionRole, QByteArrayLiteral("caption")},     {DesktopNameRole, QByteArrayLiteral("desktopName")}, {MinimizedRole, QByteArrayLiteral("minimized")},
        {WindowIdRole, QByteArrayLiteral("windowId")}, {CloseableRole, QByteArrayLiteral("closeable")},     {IconRole, QByteArrayLiteral("icon")},
    };
}

QString SwitcherModel::longestCaption() const
{
    QString longest;
    for (const auto &window : m_windows) {
        if (window && window->caption().size() > longest.size()) {
            longest = window->caption();
        }
    }
    return longest;
}

void SwitcherModel::close(int row)
{
    if (Window *window = m_windows.value(row)) {
        window->closeWindow();
    }
}

void SwitcherModel::activate(int row)
{
    m_box.choose(row);
}

const QList<QPointer<Window>> &SwitcherModel::windows() const
{
    return m_windows;
}

void SwitcherModel::setWindows(const QList<Window *> &windows)
{
    if (std::ranges::equal(m_windows, windows, {}, &QPointer<Window>::data)) {
        return;
    }
    beginResetModel();
    m_windows = QList<QPointer<Window>>(windows.begin(), windows.end());
    endResetModel();
}

Switcher::Switcher(QObject *parent)
    : QObject(parent)
{
    if (TabBox *box = TabBox::get()) {
        connect(box, &TabBox::indexChanged, this, [this, box] {
            if (m_visible) {
                setCurrentIndex(box->index());
            }
        });
    }
    if (Stage *stage = Stage::get()) {
        connect(stage, &Stage::outputsChanged, this, &Switcher::screenGeometryChanged);
    }
}

QAbstractItemModel *Switcher::model() const
{
    return m_model;
}

void Switcher::setModel(QAbstractItemModel *model)
{
    m_model = model;
    Q_EMIT modelChanged();
}

QRect Switcher::screenGeometry() const
{
    const Stage *stage = Stage::get();
    const Output *output = stage ? stage->activeOutput() : nullptr;
    return output ? output->geometry().toRect() : QRect();
}

bool Switcher::isVisible() const
{
    return m_visible;
}

void Switcher::setVisible(bool visible)
{
    if (m_visible == visible) {
        return;
    }
    if (visible) {
        Q_EMIT screenGeometryChanged();
    }
    m_visible = visible;
    Q_EMIT visibleChanged();
}

bool Switcher::isAllDesktops() const
{
    return m_all;
}

void Switcher::setAllDesktops(bool all)
{
    if (std::exchange(m_all, all) != all) {
        Q_EMIT allDesktopsChanged();
    }
}

int Switcher::currentIndex() const
{
    return m_index;
}

void Switcher::setCurrentIndex(int index)
{
    if (m_index == index) {
        return;
    }
    m_index = index;
    if (TabBox *box = TabBox::get(); box && m_model) {
        box->setIndex(index);
    }
    Q_EMIT currentIndexChanged(index);
}

bool Switcher::noModifierGrab() const
{
    return m_noModifierGrab;
}

void Switcher::setNoModifierGrab(bool on)
{
    if (std::exchange(m_noModifierGrab, on) != on) {
        Q_EMIT noModifierGrabChanged();
    }
}

bool Switcher::compositing() const
{
    return true;
}

bool Switcher::automaticallyHide() const
{
    return m_hides;
}

void Switcher::setAutomaticallyHide(bool on)
{
    if (std::exchange(m_hides, on) != on) {
        Q_EMIT automaticallyHideChanged();
    }
}

QObject *Switcher::item() const
{
    return m_item;
}

void Switcher::setItem(QObject *item)
{
    if (std::exchange(m_item, item) != item) {
        Q_EMIT itemChanged();
    }
}

TabBox::TabBox(Stage &stage, QQmlEngine &engine)
    : m_stage(stage)
    , m_engine(engine)
    , m_model(*this)
{
    theBox = this;
    QQmlEngine::setObjectOwnership(&m_model, QQmlEngine::CppOwnership);
    m_delay.setSingleShot(true);
    connect(&m_delay, &QTimer::timeout, this, &TabBox::show);
    for (Window *window : stage.desk().stack()) {
        learn(window, window->isActive());
    }
    desk::Desk &desk = stage.desk();
    connect(&desk, &desk::Desk::windowAdded, this, [this](Window *window) {
        learn(window, false);
        if (m_held) {
            reset(true);
        }
    });
    connect(&desk, &desk::Desk::windowRemoved, this, [this](Window *window) {
        m_used.removeAll(window);
        if (m_held) {
            reset(true);
        }
    });
    connect(&desk, &desk::Desk::pointerPressed, this, &TabBox::close);
    connect(&desk, &desk::Desk::pointerTurned, this, [this](int distance) {
        if (m_held) {
            turnWheel(distance);
        }
    });
    connect(&desk, &desk::Desk::activeChanged, this, [this] {
        if (Window *window = m_stage.activeWindow()) {
            learn(window, true);
        }
    });
    reconfigure();
}

TabBox::~TabBox()
{
    qDeleteAll(m_loaded);
    theBox = nullptr;
}

TabBox *TabBox::get()
{
    return theBox;
}

void TabBox::bind(Mode mode, bool forward, QAction *action)
{
    m_actions[mode][forward ? 0 : 1] = action;
    connect(action, &QAction::triggered, this, [this, mode, forward] {
        walk(mode, forward);
    });
}

QKeySequence TabBox::sequence(Mode mode, bool forward) const
{
    QAction *action = m_actions[mode][forward ? 0 : 1];
    const QList<QKeySequence> keys = action ? KGlobalAccel::self()->shortcut(action) : QList<QKeySequence>();
    return keys.isEmpty() ? QKeySequence() : keys.first();
}

TabBox::Config TabBox::read(const KConfigGroup &group)
{
    Config config;
    config.desktops = std::clamp(group.readEntry("DesktopMode", static_cast<int>(ThisDesktop)), static_cast<int>(AnyDesktop), static_cast<int>(OtherDesktops));
    config.applications = group.readEntry("ApplicationsMode", static_cast<int>(AllWindows));
    config.minimised = group.readEntry("MinimizedMode", static_cast<int>(MinimisedToo));
    config.screens = group.readEntry("MultiScreenMode", static_cast<int>(AnyScreen));
    config.minimisedLast = group.readEntry("OrderMinimizedMode", 0) == 1;
    config.stackingOrder = group.readEntry("SwitchingMode", 0) == 1;
    config.desktop = group.readEntry("ShowDesktopMode", 0) == 1;
    config.shown = group.readEntry("ShowTabBox", true);
    config.layout = group.readEntry("LayoutName", QStringLiteral("thumbnail_grid"));
    return config;
}

void TabBox::reconfigure()
{
    const KSharedConfig::Ptr all = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    all->reparseConfiguration();
    m_main = read(all->group(QStringLiteral("TabBox")));
    m_other = read(all->group(QStringLiteral("TabBoxAlternative")));
    m_delayTime = std::max(0, all->group(QStringLiteral("TabBox")).readEntry("DelayTime", 90));
    const auto main = all->group(QStringLiteral("TabBox"));
    const auto alternative = all->group(QStringLiteral("TabBoxAlternative"));
    QList<desk::ScreenEdgeCallback> callbacks;
    for (bool touch : {false, true}) {
        const char *key = touch ? "TouchBorderActivate" : "BorderActivate";
        const char *alternateKey = touch ? "TouchBorderAlternativeActivate" : "BorderAlternativeActivate";
        auto other = desk::screenEdgeNumbers(main, alternateKey, touch);
        for (uint32_t border : desk::screenEdgeNumbers(alternative, key, touch)) {
            if (!other.contains(border)) {
                other.append(border);
            }
        }
        for (uint32_t border : other) {
            callbacks.append({border, touch, [this] { return toggleEdge(WindowsAlternative); }});
        }
        for (uint32_t border : desk::screenEdgeNumbers(main, key, touch)) {
            if (!other.contains(border)) {
                callbacks.append({border, touch, [this] { return toggleEdge(Windows); }});
            }
        }
    }
    m_stage.desk().setScreenEdgeCallbacks(*this, std::move(callbacks));
}

bool TabBox::toggleEdge(Mode mode)
{
    if (m_held) {
        accept(true);
        return true;
    }
    desk::Keys *keys = desk::Keys::get();
    if (!keys || !keys->hold(*this, desk::Keys::Hold::Everything)) {
        return false;
    }
    m_mode = mode;
    m_held = m_edgeGrab = true;
    m_wheel = 0;
    m_stage.desk().holdPointer(true);
    reset(false);
    show();
    return true;
}

TabBox::Config TabBox::config() const
{
    Config config = m_mode == Windows || m_mode == Application ? m_main : m_other;
    if (m_mode == Application || m_mode == ApplicationAlternative) {
        config.applications = CurrentApplication;
    }
    return config;
}

bool TabBox::same(const Window &one, const Window &other)
{
    return (!one.desktopFileName().isEmpty() && one.desktopFileName() == other.desktopFileName()) || (one.pid() && one.pid() == other.pid());
}

bool TabBox::wantsFocus(const Window &window)
{
    return !window.isDeleted() && !window.isUnmanaged() && (window.isNormalWindow() || window.isDialog());
}

void TabBox::learn(Window *window, bool first)
{
    if (!wantsFocus(*window)) {
        m_used.removeAll(window);
        return;
    }
    if (first) {
        m_used.removeAll(window);
        m_used.append(window);
    } else if (!m_used.contains(window)) {
        const Window *active = m_stage.activeWindow();
        const bool behind = active && active != window && !m_used.isEmpty() && m_used.last() == active;
        m_used.insert(m_used.size() - (behind ? 1 : 0), window);
    }
}

Window *TabBox::addable(Window *window, const QList<Window *> &list) const
{
    if (!window || !wantsFocus(*window) || window->skipSwitcher()) {
        return nullptr;
    }
    const Config how = config();
    const auto *manager = m_stage.desk().desktopManager();
    const auto *desktop = manager ? manager->desktopItem(manager->current()) : nullptr;
    if (how.desktops != AnyDesktop && window->isOnDesktop(desktop) != (how.desktops == ThisDesktop)) {
        return nullptr;
    }
    if (how.applications == OnePerApplication) {
        if (std::ranges::any_of(list, [window](const Window *other) {
                return same(*other, *window);
            })) {
            return nullptr;
        }
    } else if (how.applications == CurrentApplication) {
        const Window *active = m_stage.activeWindow();
        if (!active || !same(*active, *window)) {
            return nullptr;
        }
    }
    if ((how.minimised == NotMinimised && window->isMinimized()) || (how.minimised == OnlyMinimised && !window->isMinimized())) {
        return nullptr;
    }
    if (how.screens != AnyScreen && (window->output() == m_stage.activeOutput()) != (how.screens == ThisScreen)) {
        return nullptr;
    }
    Window *modal = modalOf(m_stage.windows(), window, true);
    return !modal || modal == window ? window : list.contains(modal) ? nullptr : modal;
}

void TabBox::collect(bool again)
{
    const Config how = config();
    Window *start = m_stage.activeWindow();
    if (again && !m_model.windows().isEmpty() && m_model.windows().first()) {
        start = m_model.windows().first();
    }
    QList<Window *> list;
    if (how.stackingOrder) {
        for (Window *window : m_stage.desk().stack()) {
            if (Window *found = addable(window, list)) {
                if (found == start) {
                    list.removeAll(found);
                    list.prepend(found);
                } else {
                    list.append(found);
                }
            }
        }
    } else if (!m_used.isEmpty()) {
        const qsizetype count = m_used.size();
        const qsizetype from = std::max<qsizetype>(0, m_used.indexOf(start));
        for (qsizetype step = 0; step < count; ++step) {
            if (Window *found = addable(m_used[(from - step + count) % count], list)) {
                list.append(found);
            }
        }
    }
    if (how.minimisedLast) {
        std::ranges::stable_partition(list, [](const Window *window) {
            return !window->isMinimized();
        });
    }
    if (how.desktop && !list.isEmpty() && how.applications != CurrentApplication) {
        const QList<Window *> stack = m_stage.desk().stack();
        const auto desktop = std::ranges::find_if(stack, [this](const Window *window) {
            return window->isDesktop() && window->output() == m_stage.activeOutput();
        });
        if (desktop != stack.end()) {
            list.append(*desktop);
        }
    }
    m_model.setWindows(list);
}

void TabBox::reset(bool again)
{
    collect(again);
    if (!again) {
        const auto &windows = m_model.windows();
        const Window *active = m_stage.activeWindow();
        const auto at = std::ranges::find(windows, active, &QPointer<Window>::data);
        setIndex(active && at != windows.end() ? static_cast<int>(at - windows.begin()) : 0);
    } else if (!m_model.windows().value(m_index)) {
        setIndex(0);
    }
}

int TabBox::index() const
{
    return m_index;
}

void TabBox::setIndex(int index)
{
    if (index >= 0 && index < std::max(1, m_model.rowCount()) && std::exchange(m_index, index) != index) {
        Q_EMIT indexChanged();
    }
}

int TabBox::next(bool forward) const
{
    const int count = m_model.rowCount();
    return count ? (m_index + (forward ? 1 : count - 1)) % count : 0;
}

void TabBox::step(bool forward)
{
    setIndex(next(forward));
}

void TabBox::choose(int index)
{
    setIndex(index);
    accept(true);
}

void TabBox::walk(Mode mode, bool forward)
{
    if (m_held) {
        step(forward);
        return;
    }
    const QKeySequence keys = sequence(mode, forward);
    m_needed = keys.isEmpty() ? Qt::KeyboardModifiers() : keys[static_cast<uint>(keys.count() - 1)].keyboardModifiers();
    m_mode = mode;
    reset(false);
    const Window *active = m_stage.activeWindow();
    if (active && m_model.windows().contains(active)) {
        step(forward);
    }
    desk::Keys *holder = desk::Keys::get();
    if (!m_needed || !holder || !holder->hold(*this, desk::Keys::Hold::Everything)) {
        accept(false);
        return;
    }
    m_stage.desk().holdPointer(true);
    m_wheel = 0;
    m_held = true;
    m_waiting = true;
}

void TabBox::showSoon()
{
    if (m_shown || m_delay.isActive()) {
        return;
    }
    if (m_delayTime) {
        m_delay.start(m_delayTime);
    } else {
        show();
    }
}

QObject *TabBox::load(const QString &layout)
{
    const auto find = [](const QString &name) {
        const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("plasma/look-and-feel/%1/contents/windowswitcher/WindowSwitcher.qml").arg(name));
        return path.isEmpty() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kwin/tabbox/%1/contents/ui/main.qml").arg(name)) : path;
    };
    QString path = find(layout);
    if (path.isEmpty()) {
        qWarning() << "kdp-desk: there is no window switcher" << layout;
        path = find(QStringLiteral("thumbnail_grid"));
    }
    if (path.isEmpty()) {
        return nullptr;
    }
    QQmlComponent component(&m_engine, QUrl::fromLocalFile(path));
    QObject *made = component.create();
    if (!made) {
        qWarning() << "kdp-desk: the window switcher is broken:" << component.errors();
        return nullptr;
    }
    m_loaded.insert(layout, made);
    return made;
}

QQuickWindow *TabBox::window() const
{
    if (!m_item) {
        return nullptr;
    }
    auto *itself = qobject_cast<QQuickWindow *>(m_item);
    return itself ? itself : m_item->findChild<QQuickWindow *>();
}

Switcher *TabBox::switcher() const
{
    if (!m_item) {
        return nullptr;
    }
    if (auto *itself = qobject_cast<Switcher *>(m_item)) {
        return itself;
    }
    const auto *view = qobject_cast<QQuickWindow *>(m_item);
    return view ? view->contentItem()->findChild<Switcher *>() : m_item->findChild<Switcher *>();
}

void TabBox::show()
{
    if (m_stage.desk().desktopShown()) {
        m_stage.desk().setDesktopShown(false);
    }
    m_shown = true;
    const Config how = config();
    if (!how.shown) {
        return;
    }
    m_item = m_loaded.value(how.layout);
    if (!m_item) {
        m_item = load(how.layout);
    }
    if (Switcher *item = switcher()) {
        const int row = m_index;
        if (!item->model()) {
            item->setModel(&m_model);
        }
        item->setAllDesktops(how.desktops == AnyDesktop);
        item->setCurrentIndex(row);
        item->setNoModifierGrab(m_edgeGrab);
        Q_EMIT item->aboutToShow();
        disconnect(item, &Switcher::visibleChanged, this, nullptr);
        connect(item, &Switcher::visibleChanged, this, [this, item] {
            if (!item->isVisible()) {
                if (QQuickWindow *view = window()) {
                    view->hide();
                    view->destroy();
                }
                m_item = nullptr;
            }
        });
        item->setVisible(true);
    }
    if (QQuickWindow *view = window()) {
        desk::tellFocus(*view, QEvent::FocusIn, Qt::TabFocusReason);
    }
}

void TabBox::hide()
{
    m_delay.stop();
    if (std::exchange(m_shown, false)) {
        if (Switcher *item = switcher()) {
            Q_EMIT item->aboutToHide();
            if (item->automaticallyHide()) {
                item->setVisible(false);
            }
        }
    }
}

void TabBox::close()
{
    m_edgeGrab = false;
    if (std::exchange(m_held, false)) {
        m_waiting = false;
        m_stage.desk().holdPointer(false);
        if (desk::Keys *keys = desk::Keys::get()) {
            keys->drop(*this);
        }
    }
    hide();
}

void TabBox::accept(bool closing)
{
    Window *chosen = m_model.windows().value(m_index);
    if (closing) {
        close();
    }
    if (!chosen || chosen->isDeleted()) {
        return;
    }
    m_stage.activate(*chosen);
    if (chosen->isDesktop()) {
        m_stage.desk().setDesktopShown(!m_stage.desk().desktopShown());
    }
}

void TabBox::turnWheel(int delta)
{
    m_wheel += delta;
    while (std::abs(m_wheel) >= notch) {
        step(m_wheel > 0);
        m_wheel -= m_wheel > 0 ? notch : -notch;
    }
}

TabBox::Direction TabBox::match(const QKeyEvent &event, const QKeySequence &forward, const QKeySequence &backward)
{
    const auto has = [](const QKeySequence &keys, Qt::KeyboardModifiers modifiers, int key) {
        for (int at = 0; at < keys.count(); ++at) {
            if (keys[static_cast<uint>(at)] == QKeyCombination(modifiers, static_cast<Qt::Key>(key))) {
                return true;
            }
        }
        return false;
    };
    const auto either = [&](Qt::KeyboardModifiers modifiers, std::initializer_list<int> keys) {
        for (const auto &[sequence, direction] : {std::pair(&forward, Direction::Forward), std::pair(&backward, Direction::Backward)}) {
            if (std::ranges::any_of(keys, [&](int key) {
                    return has(*sequence, modifiers, key);
                })) {
                return direction;
            }
        }
        return Direction::Steady;
    };
    const Qt::KeyboardModifiers now = event.modifiers();
    if (const Direction found = either(now, {event.key()}); found != Direction::Steady || !(now & Qt::ShiftModifier)) {
        return found;
    }
    if (event.key() == Qt::Key_Tab || event.key() == Qt::Key_Backtab) {
        if (const Direction found = either(now, {Qt::Key_Backtab, Qt::Key_Tab}); found != Direction::Steady) {
            return found;
        }
    }
    return either(now & ~Qt::ShiftModifier, {event.key()});
}

void TabBox::key(QKeyEvent &event)
{
    if (event.type() != QEvent::KeyPress || !m_held) {
        return;
    }
    Direction direction = Direction::Steady;
    for (int at = 0; at < 4 && direction == Direction::Steady; ++at) {
        const auto mode = static_cast<Mode>((at + m_mode) % 4);
        direction = match(event, sequence(mode, true), sequence(mode, false));
        if (direction != Direction::Steady && mode != m_mode) {
            accept(false);
            m_mode = mode;
            QTimer::singleShot(replayTime, this, [this, direction] {
                if (m_held) {
                    reset(false);
                    step(direction == Direction::Forward);
                }
            });
            return;
        }
    }
    if (direction == Direction::Steady) {
        if (event.key() == Qt::Key_Escape) {
            close();
        } else if (m_edgeGrab && (event.key() == Qt::Key_Return || event.key() == Qt::Key_Enter)) {
            accept(true);
        } else if (QQuickWindow *view = m_shown ? window() : nullptr) {
            QKeyEvent plain(QEvent::KeyPress, event.key(), Qt::NoModifier);
            QCoreApplication::sendEvent(view, &plain);
        }
        return;
    }
    const bool forward = direction == Direction::Forward;
    if (event.isAutoRepeat() && m_index == (forward ? m_model.rowCount() - 1 : 0)) {
        return;
    }
    step(forward);
}

void TabBox::modifiers(Qt::KeyboardModifiers now)
{
    if (m_edgeGrab) {
        return;
    }
    if (std::exchange(m_waiting, false)) {
        if (now & m_needed) {
            showSoon();
        } else {
            accept(true);
        }
    } else if (m_held && !now) {
        accept(true);
    }
}

void TabBox::keysLost()
{
    m_edgeGrab = false;
    m_held = false;
    m_waiting = false;
    hide();
}
}
