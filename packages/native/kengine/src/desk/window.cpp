// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include "desk.h"
#include "stage.h"

#include <KConfigGroup>
#include <KDesktopFile>

#include <QCoreApplication>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{
constexpr uint32_t desktopLevel = 0;
constexpr uint32_t normalLevel = 2;
constexpr uint32_t typeShift = 16;
constexpr uint32_t modalHint = 1u << 24;
constexpr uint32_t unmanagedHint = 2u << 24;
constexpr int dialogType = 5;
constexpr int notificationType = 11;
constexpr int criticalNotificationType = 15;

QString iconName(const QString &app)
{
    if (app.isEmpty()) {
        return {};
    }
    const QString file = app.endsWith(QLatin1String(".desktop")) ? app : app + QLatin1String(".desktop");
    const QString path = QFileInfo(file).isAbsolute() ? file : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file);
    return path.isEmpty() ? QString() : KDesktopFile(path).readIcon();
}
}

namespace KWin
{
Tile::Tile(Window *window)
    : m_window(window)
{
    connect(window, &Window::frameGeometryChanged, this, &Tile::absoluteGeometryChanged);
}

QRectF Tile::absoluteGeometry() const
{
    return m_window->frameGeometry();
}

Window::Window(desk::Desk *desk, uint32_t number, uint32_t process, uint32_t level, uint32_t hints)
    : QObject(desk)
    , m_desk(desk)
    , m_number(number)
    , m_process(process)
    , m_level(level)
    , m_hints(hints)
    , m_icon(QIcon::fromTheme(QStringLiteral("wayland")))
{
    if (process) {
        m_program = QFileInfo(QFileInfo(QStringLiteral("/proc/%1/exe").arg(process)).symLinkTarget()).fileName();
    }
}

uint32_t Window::number() const
{
    return m_number;
}

QUuid Window::internalId() const
{
    return QUuid(0x6b647000, 0, 0x4000, 0x90, 0, 0, 0, static_cast<uchar>(m_number >> 24), static_cast<uchar>(m_number >> 16), static_cast<uchar>(m_number >> 8),
                 static_cast<uchar>(m_number));
}

int Window::pid() const
{
    return static_cast<int>(m_process);
}

QString Window::caption() const
{
    return m_caption;
}

QString Window::resourceName() const
{
    return m_program;
}

QString Window::resourceClass() const
{
    return m_app;
}

QString Window::desktopFileName() const
{
    return m_app;
}

QIcon Window::icon() const
{
    return m_icon;
}

bool Window::isActive() const
{
    return m_states & desk::Focused;
}

bool Window::isMinimized() const
{
    return m_states & desk::Minimised;
}

void Window::setMinimized(bool on)
{
    ask(desk::Minimised, on);
}

bool Window::isFullScreen() const
{
    return m_states & desk::FullScreen;
}

void Window::setFullScreen(bool on)
{
    ask(desk::FullScreen, on);
}

bool Window::isMaximized() const
{
    return m_states & desk::Maximised;
}

bool Window::isDeleted() const
{
    return m_deleted;
}

bool Window::isHidden() const
{
    return false;
}

bool Window::keepAbove() const
{
    return m_states & desk::KeptAbove;
}

void Window::setKeepAbove(bool on)
{
    ask(desk::KeptAbove, on);
}

bool Window::keepBelow() const
{
    return m_states & desk::KeptBelow;
}

void Window::setKeepBelow(bool on)
{
    ask(desk::KeptBelow, on);
}

Output *Window::output() const
{
    const Stage *stage = Stage::get();
    return stage ? stage->outputAt(m_place.center()) : nullptr;
}

int Window::stackingOrder() const
{
    const Stage *stage = Stage::get();
    return stage ? stage->stackingOrder(*this) : -1;
}

int Window::windowType() const
{
    return static_cast<int>(m_hints >> typeShift & 0xff);
}

bool Window::isDialog() const
{
    return windowType() == dialogType;
}

bool Window::isModal() const
{
    return m_hints & modalHint;
}

bool Window::isUnmanaged() const
{
    return m_hints & unmanagedHint;
}

bool Window::isManaged() const
{
    return !isUnmanaged();
}

bool Window::isClient() const
{
    return !isUnmanaged() && pid() != QCoreApplication::applicationPid();
}

bool Window::isNotification() const
{
    return windowType() == notificationType;
}

bool Window::isCriticalNotification() const
{
    return windowType() == criticalNotificationType;
}

bool Window::isCloseable() const
{
    return !isSpecialWindow();
}

bool Window::isMinimizable() const
{
    return !isSpecialWindow();
}

bool Window::isMaximizable() const
{
    return isResizable();
}

bool Window::isResizable() const
{
    return m_states & desk::Resizable;
}

bool Window::isMovable() const
{
    return !isSpecialWindow() && !isFullScreen();
}

bool Window::isNormalWindow() const
{
    return windowType() == 0 && !isSpecialWindow();
}

bool Window::isDock() const
{
    return m_hints & desk::IsDocked && m_level != desktopLevel;
}

bool Window::isDesktop() const
{
    return m_level == desktopLevel;
}

bool Window::isSpecialWindow() const
{
    return m_hints & desk::IsDocked || m_level != normalLevel;
}

bool Window::skipTaskbar() const
{
    return m_hints & desk::NotInTaskBar;
}

bool Window::skipSwitcher() const
{
    return m_hints & desk::NotInSwitcher;
}

QRectF Window::frameGeometry() const
{
    return m_place;
}

qreal Window::x() const
{
    return m_place.x();
}

qreal Window::y() const
{
    return m_place.y();
}

qreal Window::width() const
{
    return m_place.width();
}

qreal Window::height() const
{
    return m_place.height();
}

Window *Window::transientFor() const
{
    return m_desk ? m_desk->window(m_parent) : nullptr;
}

bool Window::isTransient() const
{
    return m_parent != 0;
}

bool Window::isMoving() const
{
    return m_states & desk::Moving;
}

QObject *Window::tile() const
{
    return m_tile.get();
}

void Window::setTile(QObject *tile)
{
    if (!tile && m_tile && m_desk && !m_deleted) {
        m_desk->setTile(*this, 0);
    }
}

uint32_t Window::tileEdges() const
{
    return m_states & (desk::Maximised | desk::FullScreen) ? 0 : m_states >> desk::tileShift & desk::allEdges;
}

uint32_t Window::states() const
{
    return m_states;
}

bool Window::seen() const
{
    return !(m_states & desk::Unseen);
}

void Window::closeWindow()
{
    if (m_desk && !m_deleted) {
        m_desk->close(*this);
    }
}

void Window::setMaximize(bool vertically, bool horizontally)
{
    ask(desk::Maximised, vertically && horizontally);
}

void Window::ask(uint32_t state, bool on)
{
    if (m_desk && !m_deleted && bool(m_states & state) != on) {
        m_desk->setState(*this, state, on);
    }
}

void Window::update(uint32_t level, uint32_t hints)
{
    if (m_level != level || m_hints != hints) {
        m_level = level;
        m_hints = hints;
        Q_EMIT hintsChanged();
    }
}

void Window::setCaption(const QString &caption)
{
    if (m_caption != caption) {
        m_caption = caption;
        Q_EMIT captionChanged();
    }
}

void Window::setApp(const QString &app)
{
    if (m_app == app) {
        return;
    }
    m_app = app;
    Q_EMIT windowClassChanged();
    Q_EMIT desktopFileNameChanged();
    chooseIcon();
}

void Window::setIconName(const QString &name)
{
    if (m_iconName != name) {
        m_iconName = name;
        chooseIcon();
    }
}

void Window::setIconPicture(const QImage &picture)
{
    m_iconPicture = picture;
    chooseIcon();
}

void Window::chooseIcon()
{
    const QString name = m_iconName.isEmpty() ? iconName(m_app) : m_iconName;
    if (!name.isEmpty()) {
        m_icon = QIcon::fromTheme(name);
    } else if (!m_iconPicture.isNull()) {
        m_icon = QIcon(QPixmap::fromImage(m_iconPicture));
    } else {
        m_icon = QIcon::fromTheme(QStringLiteral("wayland"));
    }
    Q_EMIT iconChanged();
}

void Window::setParentNumber(uint32_t parent)
{
    if (m_parent != parent) {
        m_parent = parent;
        Q_EMIT transientChanged();
    }
}

void Window::setStates(uint32_t states)
{
    const uint32_t changed = std::exchange(m_states, states) ^ states;
    if (changed & desk::Focused) {
        Q_EMIT activeChanged();
    }
    if (changed & desk::Minimised) {
        Q_EMIT minimizedChanged();
    }
    if (changed & desk::Maximised) {
        Q_EMIT maximizedChanged();
    }
    if (changed & desk::FullScreen) {
        Q_EMIT fullScreenChanged();
    }
    if (changed & desk::Moving) {
        Q_EMIT moveChanged();
    }
    if (changed & desk::KeptAbove) {
        Q_EMIT keepAboveChanged();
    }
    if (changed & desk::KeptBelow) {
        Q_EMIT keepBelowChanged();
    }
    if (bool(tileEdges()) != bool(m_tile)) {
        const std::unique_ptr<Tile> before = std::exchange(m_tile, tileEdges() ? std::make_unique<Tile>(this) : nullptr);
        Q_EMIT tileChanged();
    }
    if (changed & desk::Resizable) {
        Q_EMIT resizableChanged();
    }
    if (changed) {
        Q_EMIT statesChanged();
    }
}

void Window::setPlace(const QRectF &place)
{
    if (m_place != place) {
        const QRectF before = std::exchange(m_place, place);
        Q_EMIT frameGeometryChanged(before);
    }
}

void Window::markDeleted()
{
    m_deleted = true;
    Q_EMIT deletedChanged();
}
}
