// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appglyph.h"

#include "appglyphs.h"

#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QQuickWindow>
#include <QSet>
#include <QThreadPool>

#include <cmath>

namespace
{
class Glyphs : public QObject
{
    Q_OBJECT

public:
    static Glyphs *instance()
    {
        static Glyphs *self = new Glyphs;
        return self;
    }

    bool lookup(const QString &key, QImage &image)
    {
        QMutexLocker locker(&m_lock);
        const auto found = m_done.constFind(key);
        if (found == m_done.constEnd()) {
            return false;
        }
        image = *found;
        return true;
    }

    void request(const QString &key, const QString &source, int size)
    {
        {
            QMutexLocker locker(&m_lock);
            if (m_done.contains(key) || m_pending.contains(key)) {
                return;
            }
            m_pending.insert(key);
        }
        QThreadPool::globalInstance()->start([this, key, source, size]() {
            const QImage image = AppGlyphs::find(source, size, AppGlyphs::theme());
            {
                QMutexLocker locker(&m_lock);
                m_pending.remove(key);
                m_done.insert(key, image);
            }
            QMetaObject::invokeMethod(this, [this, key]() {
                Q_EMIT ready(key);
            }, Qt::QueuedConnection);
        });
    }

Q_SIGNALS:
    void ready(const QString &key);

private:
    QMutex m_lock;
    QHash<QString, QImage> m_done;
    QSet<QString> m_pending;
};
}

AppGlyph::AppGlyph(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(Glyphs::instance(), &Glyphs::ready, this, [this](const QString &key) {
        if (key == m_key) {
            refresh();
        }
    });
}

QString AppGlyph::source() const
{
    return m_source;
}

void AppGlyph::setSource(const QString &source)
{
    if (m_source == source) {
        return;
    }
    m_source = source;
    Q_EMIT sourceChanged();
    refresh();
}

QColor AppGlyph::color() const
{
    return m_color;
}

void AppGlyph::setColor(const QColor &color)
{
    if (m_color == color) {
        return;
    }
    m_color = color;
    m_tinted = QImage();
    Q_EMIT colorChanged();
    update();
}

AppGlyph::Status AppGlyph::status() const
{
    return m_status;
}

int AppGlyph::pixels() const
{
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    return int(std::lround(std::min(width(), height()) * ratio));
}

void AppGlyph::refresh()
{
    if (!isComponentComplete()) {
        return;
    }
    const int size = pixels();
    if (m_source.isEmpty() || size <= 0) {
        m_key.clear();
        m_mask = QImage();
        m_tinted = QImage();
        setStatus(m_source.isEmpty() ? Missing : Loading);
        update();
        return;
    }
    m_key = QString::number(size) + QLatin1Char('|') + m_source;
    QImage image;
    if (Glyphs::instance()->lookup(m_key, image)) {
        m_mask = image;
        m_tinted = QImage();
        setStatus(image.isNull() ? Missing : Ready);
        update();
        return;
    }
    if (m_status != Ready) {
        setStatus(Loading);
    }
    Glyphs::instance()->request(m_key, m_source, size);
}

void AppGlyph::setStatus(Status status)
{
    if (m_status == status) {
        return;
    }
    m_status = status;
    Q_EMIT statusChanged();
}

void AppGlyph::paint(QPainter *painter)
{
    if (m_mask.isNull()) {
        return;
    }
    if (m_tinted.isNull()) {
        m_tinted = QImage(m_mask.size(), QImage::Format_ARGB32_Premultiplied);
        const QRgb ink = m_color.rgba();
        for (int y = 0; y < m_mask.height(); ++y) {
            const uchar *source = m_mask.constScanLine(y);
            auto *line = reinterpret_cast<QRgb *>(m_tinted.scanLine(y));
            for (int x = 0; x < m_mask.width(); ++x) {
                const int a = source[x] * qAlpha(ink) / 255;
                line[x] = qRgba(qRed(ink) * a / 255, qGreen(ink) * a / 255, qBlue(ink) * a / 255, a);
            }
        }
    }
    const qreal side = std::min(width(), height());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(QRectF((width() - side) / 2, (height() - side) / 2, side, side), m_tinted);
}

void AppGlyph::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    refresh();
}

void AppGlyph::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        refresh();
    }
}

void AppGlyph::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickPaintedItem::itemChange(change, value);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        refresh();
    }
}

#include "appglyph.moc"
