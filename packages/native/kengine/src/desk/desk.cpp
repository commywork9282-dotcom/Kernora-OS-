// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk.h"
#include "pictures.h"
#include "virtualdesktop.h"

#include <QDebug>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <poll.h>
#include <sys/mman.h>

namespace desk
{
namespace
{
constexpr std::chrono::seconds patience(5);
constexpr uint32_t shellRole = 1;
constexpr float turnsPerPixel = 8;
constexpr double lostDigits = 0.001;

QList<uint32_t> numbers(std::span<const std::byte> bytes)
{
    QList<uint32_t> all(static_cast<qsizetype>(bytes.size() / sizeof(uint32_t)));
    std::ranges::copy(bytes.first(static_cast<size_t>(all.size()) * sizeof(uint32_t)), std::as_writable_bytes(std::span(all.data(), static_cast<size_t>(all.size()))).begin());
    return all;
}

Qt::MouseButton buttonOf(uint32_t code)
{
    switch (code) {
    case 0x110:
        return Qt::LeftButton;
    case 0x111:
        return Qt::RightButton;
    case 0x112:
        return Qt::MiddleButton;
    case 0x113:
        return Qt::BackButton;
    case 0x114:
        return Qt::ForwardButton;
    default:
        return Qt::NoButton;
    }
}
}

Desk::Desk(std::unique_ptr<kdp::Display> display)
    : m_display(std::move(display))
{
}

Desk::~Desk()
{
    m_readable.reset();
    m_writable.reset();
}

bool Desk::start()
{
    m_display->listen(home, static_cast<kdp::ConnectionEvents *>(this));
    if (!m_display->roundtrip(patience)) {
        qWarning("kdp-desk: the display engine does not answer");
        return false;
    }
    m_seat = m_display->allocate_id(kdp::ObjectType::seat);
    m_display->listen(m_seat, static_cast<kdp::SeatEvents *>(this));
    kdp::connection::get_seat(channel(), home, m_seat);
    m_desk = m_display->allocate_id(kdp::ObjectType::desk);
    m_display->listen(m_desk, static_cast<kdp::DeskEvents *>(this));
    kdp::connection::get_desk(channel(), home, m_desk);

    m_readable = std::make_unique<QSocketNotifier>(m_display->fd(), QSocketNotifier::Read);
    m_writable = std::make_unique<QSocketNotifier>(m_display->fd(), QSocketNotifier::Write);
    m_writable->setEnabled(false);
    connect(m_readable.get(), &QSocketNotifier::activated, this, &Desk::read);
    connect(m_writable.get(), &QSocketNotifier::activated, this, &Desk::flush);
    flushLater();
    return !m_lost;
}

kdp::Display &Desk::display()
{
    return *m_display;
}

kdp::Channel &Desk::channel()
{
    return m_display->channel();
}

uint32_t Desk::id() const
{
    return m_desk;
}

void Desk::read()
{
    if (!m_display->dispatch()) {
        lose();
        return;
    }
    flush();
}

void Desk::flush()
{
    m_flushPlanned = false;
    if (m_lost) {
        return;
    }
    if (!m_display->flush()) {
        lose();
        return;
    }
    m_writable->setEnabled(m_display->prepare() & POLLOUT);
}

void Desk::followPointer()
{
    if (!std::exchange(m_followsPointer, true)) {
        kdp::desk::follow_pointer(channel(), m_desk, 1);
        flushLater();
        m_display->roundtrip(patience);
    }
}

void Desk::blend(uint32_t delay)
{
    kdp::desk::blend(channel(), m_desk, delay);
    flushLater();
    m_display->roundtrip(patience);
}

void Desk::pointer_at(float x, float y)
{
    m_pointer = {x, y};
    Q_EMIT pointerFollowed();
}

void Desk::flushLater()
{
    if (!m_flushPlanned) {
        m_flushPlanned = true;
        QTimer::singleShot(0, this, &Desk::flush);
    }
}

void Desk::lose()
{
    if (!m_lost) {
        m_lost = true;
        m_readable->setEnabled(false);
        m_writable->setEnabled(false);
        Q_EMIT lost();
    }
}

KWin::Window *Desk::window(uint32_t number) const
{
    const auto at = m_windows.find(number);
    return at == m_windows.end() ? nullptr : at->second.window.get();
}

QList<KWin::Window *> Desk::stack() const
{
    QList<KWin::Window *> result;
    for (const uint32_t number : m_stack) {
        if (KWin::Window *found = window(number)) {
            result.append(found);
        }
    }
    return result;
}

QList<KWin::Window *> Desk::windows() const
{
    QList<KWin::Window *> result;
    for (const auto &[number, entry] : m_windows) {
        if (entry.window && entry.added) {
            result.append(entry.window.get());
        }
    }
    return result;
}

void Desk::holdKeys(uint32_t mode)
{
    kdp::desk::hold_keys(channel(), m_desk, mode);
    flushLater();
}

void Desk::showVirtualKeyboard(bool shown)
{
    kdp::seat::show_virtual_keyboard(channel(), m_seat, shown);
    flush();
}

void Desk::virtual_keyboard_state(uint32_t mask)
{
    m_virtualKeyboardMask = mask;
    Q_EMIT virtualKeyboardState(mask);
}

void Desk::holdPointer(bool on)
{
    kdp::desk::hold_pointer(channel(), m_desk, on ? 1 : 0);
    flushLater();
}

void Desk::catchUp()
{
    if (!m_lost && m_display->flush()) {
        read();
    }
}

const std::map<uint32_t, Screen> &Desk::screens() const
{
    return m_screens;
}

const Screen &Desk::screenOf(const QRectF &place) const
{
    static const Screen none;
    const Screen *best = m_screens.empty() ? &none : &m_screens.begin()->second;
    qreal most = 0;
    for (const auto &[name, screen] : m_screens) {
        const QRectF shared = screen.area.intersected(place);
        if (shared.width() * shared.height() > most) {
            most = shared.width() * shared.height();
            best = &screen;
        }
    }
    return *best;
}

void Desk::lower(const KWin::Window &window)
{
    constexpr uint32_t lower = 2;
    kdp::desk::shortcut_window_command(channel(), m_desk, window.number(), lower);
    flushLater();
}

void Desk::activate(const KWin::Window &window)
{
    kdp::desk::activate(channel(), m_desk, window.number());
    flushLater();
}

void Desk::close(const KWin::Window &window)
{
    kdp::desk::close(channel(), m_desk, window.number());
    flushLater();
}

void Desk::setState(const KWin::Window &window, uint32_t state, bool on)
{
    kdp::desk::set_state(channel(), m_desk, window.number(), state, on ? 1 : 0);
    flushLater();
}

void Desk::addTarget(uint32_t layer, PointerTarget &target)
{
    m_targets.insert(layer, &target);
}

void Desk::dropTarget(uint32_t layer)
{
    m_targets.remove(layer);
    if (m_under == layer) {
        m_under = 0;
    }
    if (m_finger && m_finger->second == layer) {
        m_finger.reset();
    }
}

void Desk::welcome(uint32_t, uint32_t roles, uint32_t)
{
    if (!(roles & shellRole)) {
        qWarning("kdp-desk: this connection may not be the desk");
        m_lost = true;
    }
}

void Desk::done(uint32_t)
{
}

void Desk::error(uint32_t object, uint32_t code, std::string_view message)
{
    qWarning() << "kdp-desk: error" << code << "at" << object << QByteArrayView(message);
}

void Desk::deleted(uint32_t)
{
}

void Desk::monitor(uint32_t name, std::string_view connector, std::string_view, std::string_view, uint32_t, uint32_t, uint32_t rank)
{
    m_ranks[name] = rank;
    m_connectors[name] = QString::fromUtf8(connector.data(), static_cast<qsizetype>(connector.size()));
}

void Desk::monitor_code(uint32_t name, std::string_view code)
{
    m_codes[name] = QString::fromUtf8(code.data(), static_cast<qsizetype>(code.size()));
}

void Desk::output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t)
{
    const double times = std::round(double{scale} * 10000) / 10000;
    const auto whole = [times](float length) {
        return std::round(length * times) / times;
    };
    m_screens.insert_or_assign(name, Screen{QRectF(x, y, std::round(width), std::round(height)), times, QRectF(whole(x), whole(y), whole(width), whole(height)), m_ranks[name]});
    Q_EMIT screensChanged();
}

void Desk::output_gone(uint32_t name)
{
    m_screens.erase(name);
    Q_EMIT screensChanged();
}

void Desk::dmabuf(uint64_t, kdp::UniqueFd, uint32_t)
{
}

void Desk::opened(uint32_t number, uint32_t process, uint32_t level, uint32_t hints)
{
    Entry &entry = m_windows[number];
    if (entry.window) {
        entry.window->update(level, hints);
    } else {
        entry.window = std::make_unique<KWin::Window>(this, number, process, level, hints);
        connect(entry.window.get(), &KWin::Window::activeChanged, this, &Desk::activeChanged);
    }
}

void Desk::title(uint32_t number, std::string_view title)
{
    if (KWin::Window *found = window(number)) {
        found->setCaption(QString::fromUtf8(title));
    }
}

void Desk::app(uint32_t number, std::string_view app)
{
    if (KWin::Window *found = window(number)) {
        found->setApp(QString::fromUtf8(app));
    }
}

void Desk::class_of(uint32_t number, std::string_view name, std::string_view class_name, std::string_view role, std::string_view machine)
{
    if (KWin::Window *found = window(number)) {
        found->setClass(QString::fromUtf8(name), QString::fromUtf8(class_name), QString::fromUtf8(role), QString::fromUtf8(machine));
    }
}

void Desk::rule_changed(std::string_view rule, std::string_view key, std::string_view value)
{
    Q_EMIT ruleChanged(QString::fromUtf8(rule), QString::fromUtf8(key), QString::fromUtf8(value));
}

void Desk::window_keys(uint32_t number, std::string_view keys, uint32_t fixed)
{
    if (KWin::Window *found = window(number)) {
        found->setGivenKeys(QString::fromUtf8(keys), fixed);
    }
}

void Desk::parent(uint32_t number, uint32_t parent)
{
    if (KWin::Window *found = window(number)) {
        found->setParentNumber(parent);
    }
}

void Desk::states(uint32_t number, uint32_t states)
{
    const auto at = m_windows.find(number);
    if (at != m_windows.end() && at->second.window) {
        at->second.window->setStates(states);
        if (at->second.known) {
            check(at->second);
        }
    }
}

void Desk::place(uint32_t number, float x, float y, float width, float height)
{
    const auto at = m_windows.find(number);
    if (at != m_windows.end() && at->second.window) {
        at->second.window->setPlace(QRectF(settled(x), settled(y), settled(width), settled(height)));
        check(at->second);
    }
}

void Desk::icon(uint32_t number, std::string_view name)
{
    if (KWin::Window *found = window(number)) {
        found->setIconName(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())));
    }
}

void Desk::icon_pictures(uint32_t number, kdp::UniqueFd memory, std::span<const std::byte> sizes)
{
    KWin::Window *found = window(number);
    auto known = bridge::pictureSizes(sizes);
    if (!found || !known) {
        return;
    }
    const bridge::Pictures given{std::move(memory), std::move(*known)};
    const auto points = bridge::picturePoints(given);
    if (!points) {
        return;
    }
    QList<QImage> pictures;
    const uint32_t *next = points->data();
    for (const bridge::PictureSize &size : given.sizes) {
        QImage picture = QImage(reinterpret_cast<const uchar *>(next), static_cast<int>(size.width), static_cast<int>(size.height),
                                static_cast<qsizetype>(size.width) * 4, QImage::Format_ARGB32_Premultiplied).copy();
        picture.setDevicePixelRatio(size.scale);
        pictures.append(picture);
        next += size_t{size.width} * size.height;
    }
    found->setIconPictures(pictures);
}

void Desk::colours(uint32_t number, std::string_view scheme)
{
    if (KWin::Window *found = window(number)) {
        found->setColours(QString::fromUtf8(scheme.data(), static_cast<qsizetype>(scheme.size())));
    }
}

void Desk::check(Entry &entry)
{
    KWin::Window *found = entry.window.get();
    if (!std::exchange(entry.known, true)) {
        Q_EMIT windowKnown(found);
    }
    if (found->seen() && !std::exchange(entry.added, true)) {
        Q_EMIT windowAdded(found);
    }
}

void Desk::closed(uint32_t number)
{
    m_windowDesktops.remove(number);
    const auto at = m_windows.find(number);
    if (at == m_windows.end()) {
        return;
    }
    KWin::Window *gone = at->second.window.release();
    m_windows.erase(at);
    m_stack.removeAll(number);
    if (gone) {
        gone->markDeleted();
        Q_EMIT windowRemoved(gone);
        gone->deleteLater();
    }
}

void Desk::stack(std::span<const std::byte> windows)
{
    const QList<uint32_t> before = std::exchange(m_stack, numbers(windows));
    for (qsizetype at = 0; at < m_stack.size(); ++at) {
        KWin::Window *moved = before.value(at) == m_stack[at] ? nullptr : window(m_stack[at]);
        if (moved) {
            Q_EMIT moved->stackingOrderChanged();
        }
    }
    Q_EMIT stackChanged();
}

QStringList Desk::windowDesktops(uint32_t window) const
{
    return m_windowDesktops.value(window);
}

void Desk::setWindowDesktops(uint32_t window, const QStringList &ids)
{
    kdp::desk::set_window_desktops(channel(), m_desk, window, ids.join(QLatin1Char('\n')).toStdString());
    flushLater();
}

void Desk::current_desktop(std::string_view id)
{
    Q_EMIT virtualDesktopChanged(QString::fromUtf8(id));
}

void Desk::window_desktops(uint32_t window, std::string_view ids)
{
    const auto next = QString::fromUtf8(ids).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (m_windowDesktops.value(window) != next) {
        m_windowDesktops.insert(window, next);
        if (auto *changed = this->window(window)) {
            Q_EMIT changed->desktopsChanged();
        }
    }
}

void Desk::desktop_action(uint32_t action, uint32_t window, std::string_view id, uint32_t position, std::string_view name)
{
    Q_EMIT virtualDesktopAction(action, window, QString::fromUtf8(id), position, QString::fromUtf8(name));
}

bool Desk::desktopShown() const
{
    return m_desktopShown;
}

void Desk::setDesktopShown(bool on)
{
    kdp::desk::show_desktop(channel(), m_desk, on);
    flushLater();
}

void Desk::desktop_shown(uint32_t on)
{
    if (std::exchange(m_desktopShown, on != 0) != (on != 0)) {
        Q_EMIT desktopShownChanged(on != 0);
    }
}

void Desk::workspace_swipe(uint32_t phase, uint32_t fingers, uint32_t direction, float progress)
{
    Q_EMIT workspaceSwipe(phase, fingers, direction, progress);
}

void Desk::shortcut(uint32_t token, uint32_t phase)
{
    Q_EMIT shortcutEvent(token, phase);
}

void Desk::pressed(uint32_t button)
{
    Q_EMIT pointerPressed(button);
}

void Desk::turned(float value, int32_t steps)
{
    Q_EMIT pointerTurned(steps ? steps : qRound(value * turnsPerPixel));
}

void Desk::picked(uint32_t number, float x, float y)
{
    Q_EMIT windowPicked(window(number), QPointF(x, y));
}

void Desk::rung(uint32_t number)
{
    if (auto *known = window(number)) {
        Q_EMIT bellRung(known);
    }
}

void Desk::menu_wanted(uint32_t number, float x, float y)
{
    Q_EMIT menuWanted(window(number), QPointF(x, y));
}

void Desk::pointed(float x, float y)
{
    Q_EMIT pointerMoved(QPointF(x, y));
}

void Desk::opacity(uint32_t number, float opacity)
{
    if (const auto at = m_windows.find(number); at != m_windows.end()) {
        at->second.window->updateOpacity(opacity);
    }
}

void Desk::room(uint32_t output, float x, float y, float width, float height)
{
    const auto screen = m_screens.find(output);
    const QRectF exact = screen == m_screens.end() ? QRectF() : screen->second.exact;
    const auto edge = [](qreal told, qreal end) {
        return std::abs(told - end) < lostDigits ? end : told;
    };
    m_rooms[output] = QRectF(QPointF(edge(x, exact.left()), edge(y, exact.top())), QPointF(edge(double{x} + width, exact.right()), edge(double{y} + height, exact.bottom())));
    Q_EMIT screensChanged();
}

void Desk::outline(uint32_t number, float x, float y, float width, float height)
{
    Q_EMIT outlineChanged(window(number), QRectF(settled(x), settled(y), settled(width), settled(height)));
}

QString Desk::screenCode(uint32_t output) const
{
    const auto at = m_codes.find(output);
    return at == m_codes.end() ? QString() : at->second;
}

void Desk::tile(uint32_t number, uint32_t tile)
{
    if (KWin::Window *found = window(number)) {
        Q_EMIT tileGiven(found, tile);
    }
}

void Desk::tile_pulled(uint32_t tile, uint32_t edges, float x, float y)
{
    Q_EMIT tilePulled(tile, edges, {x, y});
}

QString Desk::screenName(uint32_t output) const
{
    const auto at = m_connectors.find(output);
    return at == m_connectors.end() || at->second.isEmpty() ? QStringLiteral("KDP-%1").arg(output) : at->second;
}

double Desk::settled(float told) const
{
    const double whole = std::round(told);
    if (std::abs(whole - told) < lostDigits) {
        return whole;
    }
    for (const auto &[name, screen] : m_screens) {
        const double pixel = std::round(told * screen.scale) / screen.scale;
        if (std::abs(pixel - told) < lostDigits) {
            return pixel;
        }
    }
    return told;
}

QRectF Desk::roomOf(uint32_t output) const
{
    const auto at = m_rooms.find(output);
    if (at != m_rooms.end()) {
        return at->second;
    }
    const auto screen = m_screens.find(output);
    return screen == m_screens.end() ? QRectF() : screen->second.exact;
}

void Desk::setTile(const KWin::Window &window, uint32_t edges)
{
    kdp::desk::set_tile(channel(), m_desk, window.number(), edges);
    flushLater();
}

void Desk::pushTile(const KWin::Window &window, uint32_t sides)
{
    kdp::desk::push_tile(channel(), m_desk, window.number(), sides);
    flushLater();
}

void Desk::take(const KWin::Window &window, bool resize)
{
    kdp::desk::take(channel(), m_desk, window.number(), resize);
    flushLater();
}

void Desk::setBare(const KWin::Window &window, bool bare)
{
    kdp::desk::set_bare(channel(), m_desk, window.number(), bare);
    flushLater();
}

void Desk::setPlace(const KWin::Window &window, const QRectF &place)
{
    kdp::desk::set_rect(channel(), m_desk, window.number(), static_cast<float>(place.x()), static_cast<float>(place.y()), static_cast<float>(place.width()),
                        static_cast<float>(place.height()));
    flushLater();
}

void Desk::setSkipping(const KWin::Window &window, bool bar, bool switcher)
{
    kdp::desk::set_skipping(channel(), m_desk, window.number(), bar, switcher);
    flushLater();
}

void Desk::kill(const KWin::Window &window)
{
    kdp::desk::kill(channel(), m_desk, window.number());
    flushLater();
}

void Desk::setOpacity(const KWin::Window &window, qreal opacity)
{
    kdp::desk::set_opacity(channel(), m_desk, window.number(), static_cast<float>(opacity));
    flushLater();
}

QMarginsF Desk::frame() const
{
    return m_frame;
}

void Desk::setFrame(const QMarginsF &frame)
{
    m_frame = frame;
}

void Desk::pickWindow(uint32_t cursor)
{
    kdp::desk::pick_window(channel(), m_desk, cursor);
    flushLater();
}

void Desk::capabilities(uint32_t)
{
}

void Desk::keymap(uint32_t, kdp::UniqueFd memory, uint32_t size)
{
    Q_EMIT keymapGiven(memory.get(), size);
}

void Desk::repeat(uint32_t delay, uint32_t interval)
{
    Q_EMIT repeatGiven(delay, interval);
}

void Desk::pointer_enter(uint32_t, uint32_t layer, float x, float y)
{
    m_under = layer;
    m_buttons = Qt::NoButton;
    if (PointerTarget *target = m_targets.value(layer)) {
        target->enter(QPointF(x, y));
    }
}

void Desk::pointer_leave(uint32_t, uint32_t layer)
{
    m_under = 0;
    m_buttons = Qt::NoButton;
    if (PointerTarget *target = m_targets.value(layer)) {
        target->leave();
    }
}

void Desk::pointer_motion(uint64_t, float x, float y)
{
    if (PointerTarget *target = m_targets.value(m_under)) {
        target->move(QPointF(x, y));
    }
}

void Desk::pointer_button(uint32_t serial, uint64_t, uint32_t button, uint32_t pressed)
{
    const Qt::MouseButton known = buttonOf(button);
    m_buttons.setFlag(known, pressed != 0);
    PointerTarget *target = m_targets.value(m_under);
    if (!target || known == Qt::NoButton) {
        return;
    }
    if (pressed) {
        target->press(serial, known, m_buttons);
    } else {
        target->release(known, m_buttons);
    }
}

void Desk::pointer_axis(uint64_t, uint32_t, float, int32_t, uint32_t)
{
}

void Desk::keyboard_enter(uint32_t, uint32_t, std::span<const std::byte> keys)
{
    Q_EMIT keysHeld(true, numbers(keys));
}

void Desk::keyboard_leave(uint32_t, uint32_t)
{
    Q_EMIT keysHeld(false, {});
}

void Desk::key(uint32_t, uint64_t, uint32_t key, uint32_t pressed)
{
    Q_EMIT keyGiven(key, pressed != 0);
}

void Desk::selectKeyboardLayout(uint32_t group)
{
    kdp::seat::set_layout(channel(), m_seat, group);
    flushLater();
}

void Desk::layouts(uint32_t group, std::string_view names)
{
    Q_EMIT keyboardLayoutsChanged(group, QString::fromUtf8(names).split(u'\n'));
}

void Desk::modifiers(uint32_t, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    Q_EMIT modifiersGiven(depressed, latched, locked, group);
}

void Desk::touch_down(uint32_t serial, uint64_t, uint32_t layer, int32_t id, float x, float y)
{
    PointerTarget *target = m_targets.value(layer);
    if (!target || m_finger) {
        return;
    }
    m_finger = {id, layer};
    target->enter(QPointF(x, y));
    target->press(serial, Qt::LeftButton, Qt::LeftButton);
}

void Desk::touch_motion(uint64_t, int32_t id, float x, float y)
{
    if (m_finger && m_finger->first == id) {
        m_targets.value(m_finger->second)->move(QPointF(x, y));
    }
}

void Desk::touch_up(uint32_t, uint64_t, int32_t id)
{
    if (m_finger && m_finger->first == id) {
        const uint32_t layer = m_finger->second;
        m_targets.value(layer)->release(Qt::LeftButton, Qt::NoButton);
        if (PointerTarget *target = m_targets.value(layer)) {
            target->leave();
        }
        m_finger.reset();
    }
}

void Desk::touch_cancel()
{
    if (m_finger) {
        m_targets.value(std::exchange(m_finger, std::nullopt)->second)->leave();
    }
}

void Desk::selection(uint32_t, uint32_t, std::string_view)
{
}
}
