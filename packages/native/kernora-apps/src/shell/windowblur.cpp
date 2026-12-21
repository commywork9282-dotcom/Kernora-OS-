// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "windowblur.h"

#include <QEvent>
#include <QQuickWindow>
#include <QRegion>
#include <QTimer>

#include <KConfigGroup>
#include <KSharedConfig>
#include <KWindowEffects>
#include <Plasma/Theme>

#include <algorithm>
#include <cmath>

static QRegion roundedRegion(const QRect &rect, int radius)
{
    radius = std::min({radius, rect.width() / 2, rect.height() / 2});
    if (radius <= 0) {
        return QRegion(rect);
    }
    QRegion region(rect.adjusted(0, radius, 0, -radius));
    for (int row = 0; row < radius; ++row) {
        const double dy = radius - row - 0.5;
        const int inset = int(std::ceil(radius - std::sqrt(double(radius) * radius - dy * dy)));
        const int width = rect.width() - 2 * inset;
        if (width <= 0) {
            continue;
        }
        region += QRect(rect.x() + inset, rect.y() + row, width, 1);
        region += QRect(rect.x() + inset, rect.bottom() - row, width, 1);
    }
    return region;
}

static QRegion marks(qreal strength, qreal radius, qreal extent)
{
    constexpr int origin = 1 << 20;
    constexpr int unit = 1000;
    QRegion region(origin, origin, unit + int(std::round(strength * unit)), unit);
    region += QRect(origin + 100000, origin, 1 + int(std::round(radius * 100)), unit);
    region += QRect(origin + 300000, origin, 1 + int(std::round(extent * 10)), unit);
    return region;
}

WindowBlur::WindowBlur(QObject *parent)
    : QObject(parent)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kernorarc"))))
{
    readReduced();
    m_available = !m_reduced && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
    auto *theme = new Plasma::Theme(this);
    connect(theme, &Plasma::Theme::themeChanged, this, &WindowBlur::schedule, Qt::QueuedConnection);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("Accessibility")) {
            readReduced();
            schedule();
        }
    });
}

void WindowBlur::readReduced()
{
    m_reduced = KConfigGroup(m_watcher->config(), QStringLiteral("Accessibility")).readEntry("ReduceBlur", false);
}

WindowBlur::~WindowBlur()
{
    if (m_window) {
        KWindowEffects::enableBlurBehind(m_window, false);
    }
}

QWindow *WindowBlur::window() const
{
    return m_window;
}

void WindowBlur::setWindow(QWindow *window)
{
    if (m_window == window) {
        return;
    }
    if (m_window) {
        m_window->removeEventFilter(this);
        disconnect(m_window, nullptr, this, nullptr);
        KWindowEffects::enableBlurBehind(m_window, false);
    }
    m_pending = false;
    m_window = window;
    if (m_window) {
        m_window->installEventFilter(this);
        connect(m_window, &QWindow::visibleChanged, this, &WindowBlur::schedule);
    }
    Q_EMIT windowChanged();
    schedule();
}

QRectF WindowBlur::rect() const
{
    return m_rect;
}

void WindowBlur::setRect(const QRectF &rect)
{
    if (m_rect == rect) {
        return;
    }
    m_rect = rect;
    Q_EMIT rectChanged();
    schedule();
}

qreal WindowBlur::radius() const
{
    return m_radius;
}

void WindowBlur::setRadius(qreal radius)
{
    if (qFuzzyCompare(m_radius, radius)) {
        return;
    }
    m_radius = radius;
    Q_EMIT radiusChanged();
    schedule();
}

qreal WindowBlur::strength() const
{
    return m_strength;
}

void WindowBlur::setStrength(qreal strength)
{
    strength = std::clamp(strength, 0.0, 1.0);
    if (qFuzzyCompare(1 + m_strength, 1 + strength)) {
        return;
    }
    m_strength = strength;
    Q_EMIT strengthChanged();
    schedule();
}

qreal WindowBlur::extent() const
{
    return m_extent;
}

void WindowBlur::setExtent(qreal extent)
{
    if (qFuzzyCompare(1 + m_extent, 1 + extent)) {
        return;
    }
    m_extent = extent;
    Q_EMIT extentChanged();
    schedule();
}

bool WindowBlur::enabled() const
{
    return m_enabled;
}

void WindowBlur::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    Q_EMIT enabledChanged();
    schedule();
}

bool WindowBlur::available() const
{
    return m_available;
}

bool WindowBlur::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && (event->type() == QEvent::Expose || event->type() == QEvent::Resize)) {
        QMetaObject::invokeMethod(this, &WindowBlur::schedule, Qt::QueuedConnection);
    }
    return QObject::eventFilter(watched, event);
}

void WindowBlur::schedule()
{
    if (m_pending) {
        return;
    }
    m_pending = true;
    auto *quick = qobject_cast<QQuickWindow *>(m_window.data());
    if (quick && quick->isExposed()) {
        connect(quick, &QQuickWindow::afterAnimating, this, &WindowBlur::apply, Qt::SingleShotConnection);
        quick->update();
        return;
    }
    QTimer::singleShot(0, this, &WindowBlur::apply);
}

void WindowBlur::apply()
{
    m_pending = false;
    const bool available = !m_reduced && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
    if (available != m_available) {
        m_available = available;
        Q_EMIT availableChanged();
    }
    if (!m_window) {
        return;
    }
    const QRect rect = m_rect.toAlignedRect();
    if (!m_enabled || !m_available || rect.isEmpty()) {
        KWindowEffects::enableBlurBehind(m_window, false);
        return;
    }
    KWindowEffects::enableBackgroundContrast(m_window, false);
    KWindowEffects::enableBlurBehind(m_window, true, roundedRegion(rect, int(std::round(m_radius))) + marks(m_strength, m_radius, m_extent));
}
