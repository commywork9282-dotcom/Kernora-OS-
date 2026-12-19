// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notificationappicon.h"

#include "appicons.h"
#include "appiconsync.h"

#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QThreadPool>

#include <KConfig>
#include <KConfigGroup>
#include <KService>

namespace
{
QHash<QString, QImage> &rendered()
{
    static QHash<QString, QImage> images;
    return images;
}

KService::Ptr serviceFor(const QString &entry)
{
    if (entry.isEmpty()) {
        return {};
    }
    KService::Ptr service = entry.startsWith(QLatin1Char('/')) ? KService::serviceByDesktopPath(entry) : KService::serviceByDesktopName(entry);
    if (!service) {
        service = KService::serviceByDesktopName(entry.toLower());
    }
    return service;
}

QImage render(const QString &icon, const QString &style, const QString &shape)
{
    static QMutex lock;
    QMutexLocker locker(&lock);
    if (!icon.startsWith(QLatin1Char('/'))) {
        return AppIconSync::preview(icon, style, shape, false);
    }
    const QImage image = AppIcons::load(icon);
    if (image.isNull() || style == QLatin1String("original")) {
        return image;
    }
    return AppIcons::standard(AppIcons::wrap(image), AppIcons::shapeFromKey(shape));
}
}

NotificationAppIcon::NotificationAppIcon(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

QString NotificationAppIcon::desktopEntry() const
{
    return m_desktopEntry;
}

void NotificationAppIcon::setDesktopEntry(const QString &desktopEntry)
{
    if (m_desktopEntry == desktopEntry) {
        return;
    }
    m_desktopEntry = desktopEntry;
    Q_EMIT desktopEntryChanged();
    if (isComponentComplete()) {
        resolve();
    }
}

QString NotificationAppIcon::iconName() const
{
    return m_iconName;
}

void NotificationAppIcon::setIconName(const QString &iconName)
{
    if (m_iconName == iconName) {
        return;
    }
    m_iconName = iconName;
    Q_EMIT iconNameChanged();
    if (isComponentComplete()) {
        resolve();
    }
}

bool NotificationAppIcon::ready() const
{
    return m_ready;
}

bool NotificationAppIcon::headless() const
{
    return m_ready && m_headless;
}

bool NotificationAppIcon::valid() const
{
    return m_ready && !m_headless && !m_image.isNull();
}

void NotificationAppIcon::paint(QPainter *painter)
{
    if (!valid()) {
        return;
    }
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    const QSize target = (boundingRect().size() * ratio).toSize();
    if (!target.isEmpty() && m_scaled.size() != target) {
        m_scaled = m_image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->drawImage(boundingRect(), m_scaled.isNull() ? m_image : m_scaled);
}

void NotificationAppIcon::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    resolve();
}

void NotificationAppIcon::resolve()
{
    const quint64 request = ++m_request;
    const KService::Ptr service = m_iconName.isEmpty() ? serviceFor(m_desktopEntry) : KService::Ptr();
    if (m_iconName.isEmpty() && (!service || service->noDisplay() || service->icon().isEmpty())) {
        finish(true, {});
        return;
    }
    const KConfig config(QStringLiteral("kernorarc"), KConfig::SimpleConfig);
    const KConfigGroup settings = config.group(QStringLiteral("Icons"));
    const QString style = settings.readEntry("originalShapes", false) ? QStringLiteral("original") : QStringLiteral("default");
    const QString shape = settings.readEntry("shape", QStringLiteral("circle"));
    const QString icon = m_iconName.isEmpty() ? service->icon() : m_iconName;
    const QString key = icon + QLatin1Char('|') + style + QLatin1Char('|') + shape;
    const auto cached = rendered().constFind(key);
    if (cached != rendered().constEnd()) {
        finish(false, *cached);
        return;
    }
    if (m_ready) {
        m_ready = false;
        m_image = {};
        Q_EMIT stateChanged();
        update();
    }
    QPointer<NotificationAppIcon> self(this);
    QThreadPool::globalInstance()->start([self, request, icon, style, shape, key]() {
        const QImage image = render(icon, style, shape);
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, request, key, image]() {
                rendered().insert(key, image);
                if (self && self->m_request == request) {
                    self->finish(false, image);
                }
            },
            Qt::QueuedConnection);
    });
}

void NotificationAppIcon::finish(bool headless, const QImage &image)
{
    m_headless = headless;
    m_image = image;
    m_scaled = QImage();
    m_ready = true;
    Q_EMIT stateChanged();
    update();
}
