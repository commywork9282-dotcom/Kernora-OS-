// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame.h"

#include "decorations.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QPainter>
#include <QStyleHints>

#include <cmath>
#include <vector>

namespace desk
{
namespace
{
constexpr uint32_t leftEdge = 1;
constexpr uint32_t rightEdge = 4;
constexpr uint32_t xProperty = 1;
constexpr uint32_t leftButton = 0x110;
constexpr uint32_t rightButton = 0x111;
constexpr uint32_t middleButton = 0x112;
constexpr int leastStretch = 3;

struct Columns {
    int from = 0;
    int to = 0;
};

Columns sameColumns(const QImage &image)
{
    const int width = image.width();
    std::vector<QRgb> differs(static_cast<size_t>(width));
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 1; x < width; ++x) {
            differs[static_cast<size_t>(x)] |= line[x] ^ line[x - 1];
        }
    }
    Columns best;
    Columns now;
    for (int x = 0; x < width; ++x) {
        if (differs[static_cast<size_t>(x)]) {
            now.from = x;
        }
        now.to = x + 1;
        if (now.to - now.from > best.to - best.from) {
            best = now;
        }
    }
    return best;
}
}

Frame::Frame(Desk &desk, Decorations &decorations, KWin::Window &window, std::shared_ptr<KDecoration3::Decoration> decoration)
    : m_desk(desk)
    , m_decorations(decorations)
    , m_window(window)
    , m_decoration(std::move(decoration))
    , m_pictures(desk)
    , m_bar(desk.display().allocate_id(kdp::ObjectType::layer))
    , m_transaction(desk.display().allocate_id(kdp::ObjectType::transaction))
{
    kdp::Channel &channel = m_desk.channel();
    kdp::connection::create_layer(channel, Desk::home, m_bar);
    kdp::connection::create_transaction(channel, Desk::home, m_transaction);
    for (uint32_t &part : m_parts) {
        part = m_desk.display().allocate_id(kdp::ObjectType::layer);
        kdp::connection::create_layer(channel, Desk::home, part);
        kdp::transaction::set_parent(channel, m_transaction, part, m_bar);
    }
    kdp::transaction::set_hold(channel, m_transaction, m_parts[Middle], leftEdge | rightEdge);
    kdp::transaction::set_hold(channel, m_transaction, m_parts[Right], rightEdge);
    m_desk.addTarget(m_bar, *this);

    connect(m_decoration.get(), &KDecoration3::Decoration::damaged, this, &Frame::paintLater);
    connect(m_decoration.get(), &KDecoration3::Decoration::nextStateChanged, this, [this](const std::shared_ptr<KDecoration3::DecorationState> &state) {
        m_decoration->apply(state->clone());
        paintLater();
    });
    connect(&m_window, &KWin::Window::frameGeometryChanged, this, [this](const QRectF &before) {
        if (before.size() != m_window.frameGeometry().size()) {
            paintLater();
        }
    });
    connect(&m_window, &KWin::Window::fullScreenChanged, this, &Frame::paintLater);
    paintLater();
}

Frame::~Frame()
{
    m_desk.dropTarget(m_bar);
    kdp::Display &display = m_desk.display();
    display.destroy(m_transaction);
    for (const uint32_t part : m_parts) {
        display.destroy(part);
    }
    display.destroy(m_bar);
    m_desk.flushLater();
}

void Frame::paintLater()
{
    if (!m_painting) {
        m_painting = true;
        QMetaObject::invokeMethod(this, &Frame::paint, Qt::QueuedConnection);
    }
}

void Frame::paint()
{
    m_painting = false;
    const qreal height = m_decoration->borderTop();
    const qreal scale = m_desk.screenOf(m_window.frameGeometry()).scale;
    const QSize pixels(static_cast<int>(std::round(m_window.width() * scale)), static_cast<int>(std::round(height * scale)));
    if (pixels.isEmpty() || m_window.height() <= height || m_window.isFullScreen()) {
        return;
    }
    Pictures::Drawn drawn = m_pictures.take(pixels);
    if (!drawn.buffer) {
        return;
    }
    drawn.image.setDevicePixelRatio(scale);
    drawn.image.fill(Qt::transparent);
    QPainter painter(&drawn.image);
    painter.setRenderHint(QPainter::Antialiasing);
    m_decoration->paint(&painter, QRectF(0, 0, m_window.width(), height));
    painter.end();
    show(drawn, scale);
}

void Frame::show(const Pictures::Drawn &drawn, qreal scale)
{
    const QSize pixels = drawn.image.size();
    kdp::Channel &channel = m_desk.channel();
    const auto part = [&](Part which, int from, int to) {
        const uint32_t layer = m_parts[which];
        kdp::transaction::set_buffer(channel, m_transaction, layer, to > from ? drawn.buffer : 0, static_cast<float>(scale));
        kdp::transaction::set_crop(channel, m_transaction, layer, static_cast<float>(from), 0, static_cast<float>(to - from), static_cast<float>(pixels.height()));
    };
    if (const auto [left, right] = sameColumns(drawn.image); right - left >= leastStretch) {
        part(Left, 0, left);
        part(Middle, left, left + 1);
        part(Right, right, pixels.width());
        kdp::transaction::set_property(channel, m_transaction, m_parts[Middle], xProperty, static_cast<float>(left / scale));
        kdp::transaction::set_size(channel, m_transaction, m_parts[Middle], static_cast<float>((pixels.width() - right) / scale), static_cast<float>(pixels.height() / scale));
    } else {
        part(Left, 0, pixels.width());
        part(Middle, 0, 0);
        part(Right, 0, 0);
    }
    kdp::transaction::commit(channel, m_transaction, 0);
    if (!std::exchange(m_given, true)) {
        kdp::desk::set_frame(channel, m_desk.id(), m_window.number(), m_bar);
    }
    m_desk.flushLater();
}

QPointF Frame::onScreen(QPointF at) const
{
    return m_window.frameGeometry().topLeft() + at;
}

void Frame::hover(QEvent::Type type, QPointF at)
{
    QHoverEvent event(type, at, onScreen(at), std::exchange(m_at, at));
    QCoreApplication::sendEvent(m_decoration.get(), &event);
}

bool Frame::click(QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, m_at, onScreen(m_at), button, buttons, Qt::NoModifier);
    event.setAccepted(false);
    QCoreApplication::sendEvent(m_decoration.get(), &event);
    return event.isAccepted();
}

void Frame::enter(QPointF at)
{
    hover(QEvent::HoverEnter, at);
    hover(QEvent::HoverMove, at);
}

void Frame::leave()
{
    m_pressed.reset();
    m_hold.stop();
    hover(QEvent::HoverLeave, {-1, -1});
}

void Frame::move(QPointF at)
{
    hover(QEvent::HoverMove, at);
    if (m_pressed && (at - m_pressed->second).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance()) {
        pull();
    }
}

void Frame::press(uint32_t serial, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    if (click(QEvent::MouseButtonPress, button, buttons)) {
        m_lastClick.invalidate();
        return;
    }
    if (button == Qt::LeftButton && m_lastClick.isValid() && !m_lastClick.hasExpired(QGuiApplication::styleHints()->mouseDoubleClickInterval())) {
        m_lastClick.invalidate();
        m_decorations.titleBarPressedTwice(m_window);
        return;
    }
    if (const uint32_t code = button == Qt::LeftButton ? leftButton : button == Qt::RightButton ? rightButton : button == Qt::MiddleButton ? middleButton : 0) {
        const QPointF at = onScreen(m_at);
        kdp::desk::press_bar(m_desk.channel(), m_desk.id(), m_window.number(), code, serial, static_cast<float>(at.x()), static_cast<float>(at.y()));
        m_desk.flushLater();
    }
    if (button == Qt::LeftButton) {
        m_lastClick.start();
        m_pressed = {serial, m_at};
        m_hold.start(QGuiApplication::styleHints()->startDragTime(), this);
    }
}

void Frame::release(Qt::MouseButton button, Qt::MouseButtons buttons)
{
    if (button == Qt::LeftButton) {
        m_pressed.reset();
        m_hold.stop();
    }
    click(QEvent::MouseButtonRelease, button, buttons);
}

void Frame::pull()
{
    m_hold.stop();
    if (const auto pressed = std::exchange(m_pressed, std::nullopt); pressed && m_window.isMovable()) {
        m_lastClick.invalidate();
        kdp::desk::begin_move(m_desk.channel(), m_desk.id(), m_window.number(), pressed->first);
        m_desk.flushLater();
    }
}

void Frame::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_hold.timerId()) {
        pull();
    }
}
}
