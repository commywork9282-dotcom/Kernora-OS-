// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "heap_layout.h"

#include <QPointer>
#include <QQuickItem>

class QQmlEngine;

namespace KWin
{
class HeapCell;

class HeapLayout : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(PlacementMode placementMode READ placementMode WRITE setPlacementMode NOTIFY placementModeChanged)
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)

public:
    enum PlacementMode : uint { Rows, Columns };
    Q_ENUM(PlacementMode)

    using QQuickItem::QQuickItem;

    PlacementMode placementMode() const;
    void setPlacementMode(PlacementMode mode);
    bool isReady() const;
    void add(HeapCell &cell);
    void remove(HeapCell &cell);

    Q_INVOKABLE void forceLayout();

Q_SIGNALS:
    void placementModeChanged();
    void readyChanged();

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void updatePolish() override;

private:
    QList<HeapCell *> m_cells;
    desk::HeapShape m_shape;
    bool m_ready = false;
};

class HeapCell : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(KWin::HeapLayout *layout READ layout WRITE setLayout NOTIFY layoutChanged)
    Q_PROPERTY(QQuickItem *contentItem READ contentItem WRITE setContentItem NOTIFY contentItemChanged)
    Q_PROPERTY(qreal partialActivationFactor READ partialActivationFactor WRITE setPartialActivationFactor NOTIFY partialActivationFactorChanged)
    Q_PROPERTY(bool shouldLayout READ shouldLayout WRITE setShouldLayout NOTIFY shouldLayoutChanged)
    Q_PROPERTY(qreal offsetX READ offsetX WRITE setOffsetX NOTIFY offsetChanged)
    Q_PROPERTY(qreal offsetY READ offsetY WRITE setOffsetY NOTIFY offsetChanged)
    Q_PROPERTY(qreal naturalX READ naturalX WRITE setNaturalX NOTIFY naturalChanged)
    Q_PROPERTY(qreal naturalY READ naturalY WRITE setNaturalY NOTIFY naturalChanged)
    Q_PROPERTY(qreal naturalWidth READ naturalWidth WRITE setNaturalWidth NOTIFY naturalChanged)
    Q_PROPERTY(qreal naturalHeight READ naturalHeight WRITE setNaturalHeight NOTIFY naturalChanged)
    Q_PROPERTY(QString persistentKey READ persistentKey WRITE setPersistentKey NOTIFY persistentKeyChanged)
    Q_PROPERTY(qreal bottomMargin READ bottomMargin WRITE setBottomMargin NOTIFY bottomMarginChanged)

public:
    using QQuickItem::QQuickItem;
    ~HeapCell() override;

    HeapLayout *layout() const;
    void setLayout(HeapLayout *layout);
    QQuickItem *contentItem() const;
    void setContentItem(QQuickItem *item);
    qreal partialActivationFactor() const;
    void setPartialActivationFactor(qreal factor);
    bool shouldLayout() const;
    void setShouldLayout(bool should);
    qreal offsetX() const;
    void setOffsetX(qreal x);
    qreal offsetY() const;
    void setOffsetY(qreal y);
    qreal naturalX() const;
    void setNaturalX(qreal x);
    qreal naturalY() const;
    void setNaturalY(qreal y);
    qreal naturalWidth() const;
    void setNaturalWidth(qreal width);
    qreal naturalHeight() const;
    void setNaturalHeight(qreal height);
    QString persistentKey() const;
    void setPersistentKey(const QString &key);
    qreal bottomMargin() const;
    void setBottomMargin(qreal margin);

    QRectF natural() const;
    void place(const QRectF &room, bool animated);

Q_SIGNALS:
    void layoutChanged();
    void contentItemChanged();
    void partialActivationFactorChanged();
    void shouldLayoutChanged();
    void offsetChanged();
    void naturalChanged();
    void persistentKeyChanged();
    void bottomMarginChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    void setNatural(const QRectF &natural);
    void setOffset(const QPointF &offset);
    void followParents();
    void moveContent();

    QPointer<HeapLayout> m_layout;
    QPointer<QQuickItem> m_content;
    QMetaObject::Connection m_contentParent;
    QList<QMetaObject::Connection> m_parents;
    QString m_key;
    QRectF m_natural;
    QPointF m_offset;
    qreal m_factor = 1;
    qreal m_bottom = 0;
    bool m_should = true;
};

void registerHeap(QQmlEngine &engine);
}
