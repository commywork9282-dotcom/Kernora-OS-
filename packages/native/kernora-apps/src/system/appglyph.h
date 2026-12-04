// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

class AppGlyph : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)

public:
    enum Status {
        Loading,
        Ready,
        Missing,
    };
    Q_ENUM(Status)

    explicit AppGlyph(QQuickItem *parent = nullptr);

    QString source() const;
    void setSource(const QString &source);
    QColor color() const;
    void setColor(const QColor &color);
    Status status() const;

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void sourceChanged();
    void colorChanged();
    void statusChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void refresh();
    void setStatus(Status status);
    int pixels() const;

    QString m_source;
    QColor m_color = Qt::white;
    Status m_status = Loading;
    QString m_key;
    QImage m_mask;
    QImage m_tinted;
};
