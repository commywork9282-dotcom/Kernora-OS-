// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include "desk.h"
#include "kind.h"
#include "stage.h"
#include "tilings.h"
#include "virtualdesktop.h"

#include <KConfigGroup>

#include <KLocalizedString>
#include <QFileInfo>
#include <QGuiApplication>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace
{
constexpr uint32_t normalLevel = 2;
constexpr uint32_t typeShift = 16;
constexpr uint32_t modalHint = 1u << 24;
constexpr uint32_t unmanagedHint = 2u << 24;
constexpr uint32_t exactHint = bridge::exactTrait << 24;
constexpr uint32_t classedHint = bridge::classedTrait << 24;
constexpr uint32_t resizing = 8;
constexpr int aboveLayer = 3;
constexpr int belowLayer = 1;
constexpr int activeLayer = 5;
constexpr int filledAlong = 1, filledAcross = 2, filled = filledAlong | filledAcross;
constexpr std::array<int, 17> publicTypes{0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
}

namespace KWin
{
SideTile::SideTile(Window *window)
    : m_window(window)
{
    connect(window, &Window::frameGeometryChanged, this, &SideTile::absoluteGeometryChanged);
}

QRectF SideTile::relativeGeometry() const
{
    const Output *output = m_window->output();
    const uint32_t edges = m_window->tileEdges();
    if (!output || !edges) {
        return {};
    }
    const QRectF screen = output->exact();
    const QRectF frame = m_window->frameGeometry();
    QRectF share(0, 0, 1, 1);
    if (!(edges & 1)) {
        share.setLeft((frame.left() - screen.left()) / screen.width());
    }
    if (!(edges & 2)) {
        share.setTop((frame.top() - screen.top()) / screen.height());
    }
    if (!(edges & 4)) {
        share.setRight((frame.right() - screen.left()) / screen.width());
    }
    if (!(edges & 8)) {
        share.setBottom((frame.bottom() - screen.top()) / screen.height());
    }
    return share;
}

QRectF SideTile::absoluteGeometryInScreen() const
{
    const Output *output = m_window->output();
    const QSizeF size = output ? output->exact().size() : QSizeF();
    const QRectF share = relativeGeometry();
    return {std::round(share.x() * size.width()), std::round(share.y() * size.height()), std::round(share.width() * size.width()), std::round(share.height() * size.height())};
}

QRectF SideTile::absoluteGeometry() const
{
    const Output *output = m_window->output();
    return output ? absoluteGeometryInScreen().translated(output->exact().topLeft()) : QRectF();
}

Window::Window(desk::Desk *desk, uint32_t number, uint32_t process, uint32_t level, uint32_t hints)
    : QObject(desk)
    , m_desk(desk)
    , m_number(number)
    , m_process(process)
    , m_level(level)
    , m_hints(hints)
{
    m_icon = chooseIcon();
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
    QString whole = m_caption;
    if (!m_shortcut.isEmpty()) {
        whole += QStringLiteral(" {") + m_shortcut.toString() + QLatin1Char('}');
    }
    if (unresponsive()) {
        whole += QLatin1Char(' ') + i18nc("Application is not responding, appended to window title", "(Not Responding)");
    }
    return whole;
}

QString Window::captionNormal() const
{
    return m_caption;
}

bool Window::unresponsive() const
{
    return m_states & desk::NotResponding;
}

QString Window::resourceName() const
{
    return m_name;
}

QString Window::resourceClass() const
{
    return m_class;
}

QString Window::windowRole() const
{
    return m_role;
}

QString Window::clientMachine() const
{
    return m_machine;
}

QString Window::desktopFileName() const
{
    return m_hints & classedHint ? QString() : m_app;
}

QIcon Window::icon() const
{
    return m_icon.icon;
}

const desk::WindowIcon &Window::chosenIcon() const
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

uint32_t Window::kind() const
{
    return m_hints >> typeShift & 0xff;
}

int Window::windowType() const
{
    return kind() < publicTypes.size() ? publicTypes[kind()] : 0;
}

bool Window::isDialog() const
{
    return kind() == bridge::DialogKind;
}

bool Window::isToolbar() const
{
    return kind() == bridge::ToolbarKind;
}

bool Window::isMenu() const
{
    return kind() == bridge::MenuKind;
}

bool Window::isUtility() const
{
    return kind() == bridge::UtilityKind;
}

bool Window::isSplash() const
{
    return kind() == bridge::SplashKind;
}

bool Window::isDropdownMenu() const
{
    return kind() == bridge::DropdownMenuKind;
}

bool Window::isPopupMenu() const
{
    return kind() == bridge::PopupMenuKind;
}

bool Window::isTooltip() const
{
    return kind() == bridge::TooltipKind;
}

bool Window::isComboBox() const
{
    return kind() == bridge::ComboBoxKind;
}

bool Window::isDragIcon() const
{
    return kind() == bridge::DragIconKind;
}

bool Window::isOnScreenDisplay() const
{
    return kind() == bridge::OnScreenDisplayKind;
}

bool Window::isAppletPopup() const
{
    return kind() == bridge::AppletPopupKind;
}

bool Window::isPopupWindow() const
{
    return isDropdownMenu() || isPopupMenu() || isTooltip() || isComboBox();
}

bool Window::demandsAttention() const
{
    return m_states & desk::DemandsAttention;
}

QList<VirtualDesktop *> Window::desktops() const
{
    QList<VirtualDesktop *> result;
    if (const auto *manager = m_desk ? m_desk->desktopManager() : nullptr) {
        for (const QString &id : m_desk->windowDesktops(m_number)) {
            if (VirtualDesktop *desktop = manager->desktopItem(id)) {
                result.append(desktop);
            }
        }
    }
    return result;
}

bool Window::isOnAllDesktops() const
{
    return !m_desk || m_desk->windowDesktops(m_number).isEmpty();
}

void Window::setDesktops(const QList<VirtualDesktop *> &desktops)
{
    const auto *manager = m_desk ? m_desk->desktopManager() : nullptr;
    if (!manager || desktops.size() > static_cast<qsizetype>(manager->count())) {
        return;
    }
    QStringList ids;
    for (const auto *desktop : desktops) {
        if (!desktop || manager->desktopItem(desktop->id()) != desktop) {
            return;
        }
        if (!ids.contains(desktop->id())) {
            ids.append(desktop->id());
        }
    }
    m_desk->setWindowDesktops(m_number, ids);
}

void Window::setOnAllDesktops(bool on)
{
    const auto *manager = m_desk ? m_desk->desktopManager() : nullptr;
    if (manager && on != isOnAllDesktops()) {
        m_desk->setWindowDesktops(m_number, on ? QStringList() : QStringList{manager->current()});
    }
}

bool Window::isOnDesktop(const VirtualDesktop *desktop) const
{
    return !desktop || isOnAllDesktops() || desktops().contains(desktop);
}

QStringList Window::activities() const
{
    return {};
}

int Window::layer() const
{
    if (m_level != normalLevel) {
        return static_cast<int>(m_level);
    }
    return isFullScreen() && isActive() ? activeLayer : keepAbove() ? aboveLayer : keepBelow() ? belowLayer : static_cast<int>(m_level);
}

int Window::maximizeMode() const
{
    return isMaximized() ? filled : (m_states & desk::MaximisedAlong ? filledAlong : 0) | (m_states & desk::MaximisedAcross ? filledAcross : 0);
}

bool Window::noBorder() const
{
    return !(m_states & desk::Framed);
}

bool Window::mayBeBare() const
{
    return m_states & (desk::Framed | desk::Undressed);
}

void Window::setNoBorder(bool on)
{
    if (m_desk && mayBeBare() && on != noBorder()) {
        m_desk->setBare(*this, on);
    }
}

bool Window::isFullScreenable() const
{
    return !isLayer() && !isSpecialWindow() && !(m_states & desk::NotFullScreenable);
}

bool Window::isResizing() const
{
    return m_states & resizing;
}

qreal Window::opacity() const
{
    return m_opacity;
}

void Window::setOpacity(qreal opacity)
{
    const qreal wanted = std::isnan(opacity) ? m_opacity : std::clamp(opacity, 0.0, 1.0);
    if (m_desk && !m_deleted && m_opacity != wanted) {
        m_desk->setOpacity(*this, wanted);
        updateOpacity(wanted);
    }
}

void Window::updateOpacity(qreal opacity)
{
    const qreal old = std::exchange(m_opacity, opacity);
    if (old != opacity) {
        Q_EMIT opacityChanged(this, old);
    }
}

bool Window::isModal() const
{
    return m_hints & modalHint;
}

bool Window::isUnmanaged() const
{
    return m_hints & unmanagedHint;
}

bool Window::isX11() const
{
    return m_hints & exactHint;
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
    return kind() == bridge::NotificationKind;
}

bool Window::isCriticalNotification() const
{
    return kind() == bridge::CriticalNotificationKind;
}

bool Window::isCloseable() const
{
    return isLayer() || (!isDesktop() && !isDock() && !(m_states & desk::NotClosable));
}

bool Window::isMinimizable() const
{
    return !isLayer() && !isAppletPopup() && (!isSpecialWindow() || isTransient()) && !(m_states & desk::NotMinimisable);
}

bool Window::isMaximizable() const
{
    return isResizable() && !isAppletPopup() && !(m_states & desk::NotMaximisable);
}

bool Window::isResizable() const
{
    return !isSpecialWindow() && m_states & desk::Resizable;
}

bool Window::isMovable() const
{
    return !isFullScreen() && isMovableAcrossScreens();
}

bool Window::isMovableAcrossScreens() const
{
    return !isLayer() && !isAppletPopup() && (!isSpecialWindow() || isSplash() || isToolbar()) && !(m_states & desk::NotMovable);
}

bool Window::isNormalWindow() const
{
    return kind() == bridge::NormalKind;
}

bool Window::isDock() const
{
    return kind() == bridge::DockKind;
}

bool Window::isDesktop() const
{
    return kind() == bridge::DesktopKind;
}

bool Window::isSpecialWindow() const
{
    return isDesktop() || isDock() || isSplash() || isToolbar() || isNotification() || isOnScreenDisplay() || isCriticalNotification();
}

bool Window::isLayer() const
{
    return m_hints & desk::IsDocked;
}

bool Window::skipTaskbar() const
{
    return m_hints & desk::NotInTaskBar;
}

void Window::setSkipTaskbar(bool on)
{
    skip(desk::NotInTaskBar, on);
}

void Window::setSkipSwitcher(bool on)
{
    skip(desk::NotInSwitcher, on);
}

void Window::skip(uint32_t hint, bool on)
{
    const uint32_t hints = on ? m_hints | hint : m_hints & ~hint;
    if (m_desk && !m_deleted && hints != m_hints) {
        update(m_level, hints);
        m_desk->setSkipping(*this, skipTaskbar(), skipSwitcher());
    }
}

bool Window::skipSwitcher() const
{
    return m_hints & desk::NotInSwitcher;
}

QRectF Window::frameGeometry() const
{
    return m_place;
}

void Window::setFrameGeometry(const QRectF &place)
{
    if (!m_desk || m_deleted || place == m_place || !(place.width() >= 1 && place.height() >= 1)) {
        return;
    }
    m_desk->setPlace(*this, place);
    if (place.size() == m_place.size() && !isLayer() && !isSpecialWindow()) {
        setPlace(place);
    }
}

QRectF Window::clientGeometry() const
{
    return m_desk && !noBorder() && !isFullScreen() ? m_place - m_desk->frame() : m_place;
}

QRectF Window::rect() const
{
    return QRectF(QPointF(), m_place.size());
}

QPointF Window::pos() const
{
    return m_place.topLeft();
}

QSizeF Window::size() const
{
    return m_place.size();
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
    return m_tile ? static_cast<QObject *>(m_tile) : m_side.get();
}

void Window::setTile(QObject *tile)
{
    if (!m_desk || m_deleted || tile == this->tile()) {
        return;
    }
    if (!tile) {
        m_desk->setTile(*this, 0);
    } else if (auto *into = qobject_cast<Tile *>(tile); into && !into->isLayout() && desk::Tilings::get()) {
        desk::Tilings::get()->put(*this, into);
    }
}

void Window::seat(Tile *tile)
{
    if (m_tile == tile) {
        return;
    }
    if (m_tile) {
        m_tile->removeWindow(*this);
    }
    m_tile = tile;
    if (tile) {
        tile->addWindow(*this);
    }
    Q_EMIT tileChanged(this->tile());
}

Tile *Window::seatedIn() const
{
    return m_tile;
}

uint32_t Window::tileEdges() const
{
    return m_states & (desk::Maximised | desk::FullScreen | desk::InFreeTile) ? 0 : m_states >> desk::tileShift & desk::allEdges;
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
    const int mode = (vertically ? filledAlong : 0) | (horizontally ? filledAcross : 0);
    if (m_desk && !m_deleted && mode != maximizeMode()) {
        m_desk->setState(*this, mode == filledAlong ? desk::MaximisedAlong : mode == filledAcross ? desk::MaximisedAcross : desk::Maximised, mode != 0);
    }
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
        const uint32_t changed = std::exchange(m_hints, hints) ^ hints;
        m_level = level;
        if (changed & (unmanagedHint | exactHint | classedHint)) {
            refreshIcon();
        }
        Q_EMIT hintsChanged();
        if (changed & desk::NotInTaskBar) {
            Q_EMIT skipTaskbarChanged();
        }
        if (changed & desk::NotInSwitcher) {
            Q_EMIT skipSwitcherChanged();
        }
    }
}

void Window::setCaption(const QString &caption)
{
    if (m_caption != caption) {
        m_caption = caption;
        Q_EMIT captionNormalChanged();
        Q_EMIT captionChanged();
    }
}

void Window::setApp(const QString &app)
{
    if (m_app == app) {
        return;
    }
    m_app = app;
    Q_EMIT desktopFileNameChanged();
    refreshIcon();
}

void Window::setClass(const QString &name, const QString &className, const QString &role, const QString &machine)
{
    m_machine = machine;
    const bool renamed = std::exchange(m_name, name) != name;
    if (std::exchange(m_class, className) != className || renamed) {
        Q_EMIT windowClassChanged();
    }
    if (std::exchange(m_role, role) != role) {
        Q_EMIT windowRoleChanged();
    }
}

void Window::setIconName(const QString &name)
{
    if (m_iconName != name || !m_pictures.isEmpty()) {
        m_iconName = name;
        m_pictures.clear();
        refreshIcon();
    }
}

void Window::setIconPictures(const QList<QImage> &pictures)
{
    m_pictures = pictures;
    refreshIcon();
}

QString Window::colours() const
{
    return m_colours;
}

void Window::setColours(const QString &colours)
{
    if (m_colours != colours) {
        m_colours = colours;
        Q_EMIT coloursChanged();
    }
}

void Window::setShortcut(const QKeySequence &shortcut)
{
    if (m_shortcut != shortcut) {
        m_shortcut = shortcut;
        Q_EMIT captionChanged();
    }
}

void Window::setGivenKeys(const QString &keys, bool fixed)
{
    m_givenKeys = keys;
    m_keysFixed = fixed;
    Q_EMIT keysGiven();
}

desk::WindowIcon Window::chooseIcon() const
{
    using desk::WindowIcon;
    const QString program = m_hints & classedHint ? QString() : desk::iconOfProgram(m_app);
    if (!(m_hints & exactHint)) {
        if (WindowIcon own = WindowIcon::named(m_iconName); !own.icon.isNull()) {
            return own;
        }
        if (!m_pictures.isEmpty()) {
            return WindowIcon::ofPictures(m_pictures);
        }
        return WindowIcon::named(program.isEmpty() ? QStringLiteral("kdp") : program);
    }
    if (isUnmanaged()) {
        return {};
    }
    if (!program.isEmpty()) {
        return WindowIcon::named(program);
    }
    if (!m_pictures.isEmpty()) {
        return WindowIcon::ofX11(m_pictures, qGuiApp->devicePixelRatio());
    }
    if (const Window *parent = transientFor(); parent && !parent->icon().isNull()) {
        return parent->m_icon;
    }
    return WindowIcon::ofClass(m_app);
}

void Window::refreshIcon()
{
    m_icon = chooseIcon();
    Q_EMIT iconChanged();
}

void Window::setParentNumber(uint32_t parent)
{
    if (m_parent != parent) {
        m_parent = parent;
        if (m_hints & exactHint && m_pictures.isEmpty()) {
            refreshIcon();
        }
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
    if (changed & desk::anyMaximised) {
        Q_EMIT maximizedChanged();
    }
    if (changed & desk::FullScreen) {
        Q_EMIT fullScreenChanged();
    }
    if (changed & desk::Moving) {
        Q_EMIT moveChanged();
    }
    if (changed & (desk::Moving | resizing)) {
        Q_EMIT moveResizedChanged();
        if (isMoving() || isResizing()) {
            Q_EMIT interactiveMoveResizeStarted();
        } else {
            Q_EMIT interactiveMoveResizeFinished();
        }
    }
    if (changed & desk::NotResponding) {
        Q_EMIT unresponsiveChanged(unresponsive());
        Q_EMIT captionChanged();
    }
    if (changed & desk::DemandsAttention) {
        Q_EMIT demandsAttentionChanged();
    }
    if (changed & desk::KeptAbove) {
        Q_EMIT keepAboveChanged();
    }
    if (changed & desk::KeptBelow) {
        Q_EMIT keepBelowChanged();
    }
    if (bool(tileEdges()) != bool(m_side)) {
        const std::unique_ptr<SideTile> before = std::exchange(m_side, tileEdges() ? std::make_unique<SideTile>(this) : nullptr);
        Q_EMIT tileChanged(this->tile());
    }
    if (changed & (desk::Resizable | desk::NotMaximisable)) {
        Q_EMIT resizableChanged();
    }
    if (changed & desk::NotClosable) {
        Q_EMIT closeableChanged(isCloseable());
    }
    if (changed & desk::NotMinimisable) {
        Q_EMIT minimizeableChanged(isMinimizable());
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
    Q_EMIT closed();
}
}
