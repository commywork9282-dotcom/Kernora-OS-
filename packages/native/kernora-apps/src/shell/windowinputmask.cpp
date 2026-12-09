// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "windowinputmask.h"

#include <QQuickWindow>
#include <QRegion>
#include <QTimer>

WindowInputMask::WindowInputMask(QObject *parent)
    : QObject(parent)
{
}

QWindow *WindowInputMask::window() const
{
    return m_window;
}

void WindowInputMask::setWindow(QWindow *window)
{
    if (m_window == window) {
        return;
    }
    if (m_window) {
        disconnect(m_window, nullptr, this, nullptr);
    }
    m_window = window;
    m_reset = true;
    if (m_window) {
        connect(m_window, &QWindow::visibleChanged, this, &WindowInputMask::onVisibleChanged);
    }
    Q_EMIT windowChanged();
    schedule();
}

QRectF WindowInputMask::rect() const
{
    return m_rect;
}

void WindowInputMask::setRect(const QRectF &rect)
{
    if (m_rect == rect) {
        return;
    }
    m_rect = rect;
    Q_EMIT rectChanged();
    schedule();
}

void WindowInputMask::onVisibleChanged(bool visible)
{
    if (visible) {
        m_reset = true;
        schedule();
    }
}

void WindowInputMask::schedule()
{
    if (m_pending) {
        return;
    }
    m_pending = true;
    auto *quick = qobject_cast<QQuickWindow *>(m_window.data());
    if (quick && quick->isVisible()) {
        connect(quick, &QQuickWindow::afterAnimating, this, &WindowInputMask::apply, Qt::SingleShotConnection);
        quick->update();
        return;
    }
    QTimer::singleShot(0, this, &WindowInputMask::apply);
}

void WindowInputMask::apply()
{
    m_pending = false;
    if (!m_window || !m_window->isVisible()) {
        return;
    }
    QRect rect = m_rect.toAlignedRect().intersected(QRect(QPoint(0, 0), m_window->size()));
    if (rect.isEmpty()) {
        rect = QRect(0, 0, 1, 1);
    }
    if (m_reset) {
        m_reset = false;
        m_window->setMask(QRegion());
    }
    m_window->setMask(QRegion(rect));
}
