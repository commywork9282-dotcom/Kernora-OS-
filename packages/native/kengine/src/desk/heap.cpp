// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "heap.h"

#include <QFile>
#include <QQmlAbstractUrlInterceptor>
#include <QQmlEngine>

#include <algorithm>
#include <cmath>

namespace KWin
{
namespace
{
constexpr const char *module = "org.kde.kwin.private.effects";
const QString folder = QStringLiteral("/org/kde/kwin/private/effects/");

class OwnModule final : public QQmlAbstractUrlInterceptor
{
public:
    QUrl intercept(const QUrl &url, DataType type) override
    {
        return type == QmldirFile && url.path().endsWith(folder + QStringLiteral("qmldir")) ? QUrl(QStringLiteral("qrc:/kdp/heap/qmldir")) : url;
    }
};
}

HeapLayout::PlacementMode HeapLayout::placementMode() const
{
    return m_shape.columns ? Columns : Rows;
}

void HeapLayout::setPlacementMode(PlacementMode mode)
{
    if (placementMode() != mode) {
        m_shape.columns = mode == Columns;
        polish();
        Q_EMIT placementModeChanged();
    }
}

bool HeapLayout::isReady() const
{
    return m_ready;
}

void HeapLayout::add(HeapCell &cell)
{
    if (!m_cells.contains(&cell)) {
        m_cells.append(&cell);
        polish();
    }
}

void HeapLayout::remove(HeapCell &cell)
{
    if (m_cells.removeOne(&cell)) {
        polish();
    }
}

void HeapLayout::forceLayout()
{
    updatePolish();
}

void HeapLayout::geometryChange(const QRectF &now, const QRectF &before)
{
    if (now.size() != before.size()) {
        polish();
    }
    QQuickItem::geometryChange(now, before);
}

void HeapLayout::updatePolish()
{
    if (!(width() > 0 && height() > 0)) {
        return;
    }
    std::ranges::sort(m_cells, {}, &HeapCell::persistentKey);
    qreal taken = 0;
    for (const HeapCell *cell : std::as_const(m_cells)) {
        taken += cell->naturalWidth() * cell->naturalHeight();
    }
    const qreal scale = taken > 0 ? std::clamp(std::sqrt(width() * height() / taken) * 0.7, 0.1, 10.0) : 10;
    QList<QRectF> windows;
    for (const HeapCell *cell : std::as_const(m_cells)) {
        windows.append(cell->natural().adjusted(0, 0, 0, cell->bottomMargin() / scale));
    }
    const QList<QRectF> rooms = desk::arrangeHeap(size(), windows, m_shape);
    const QList<HeapCell *> cells = m_cells;
    for (qsizetype at = 0; at < cells.size(); ++at) {
        cells[at]->place(rooms[at], m_ready);
    }
    if (!std::exchange(m_ready, true)) {
        Q_EMIT readyChanged();
    }
}

HeapCell::~HeapCell()
{
    if (m_layout) {
        m_layout->remove(*this);
    }
    for (const auto &parent : std::as_const(m_parents)) {
        disconnect(parent);
    }
}

HeapLayout *HeapCell::layout() const
{
    return m_layout;
}

void HeapCell::setLayout(HeapLayout *layout)
{
    if (m_layout == layout) {
        return;
    }
    if (m_layout) {
        m_layout->remove(*this);
    }
    m_layout = layout;
    if (m_layout && m_should) {
        m_layout->add(*this);
    }
    moveContent();
    Q_EMIT layoutChanged();
}

QQuickItem *HeapCell::contentItem() const
{
    return m_content;
}

void HeapCell::setContentItem(QQuickItem *item)
{
    if (m_content == item) {
        return;
    }
    disconnect(m_contentParent);
    m_content = item;
    if (item) {
        m_contentParent = connect(item, &QQuickItem::parentChanged, this, &HeapCell::moveContent);
        item->setVisible(isVisible());
    }
    moveContent();
    Q_EMIT contentItemChanged();
}

qreal HeapCell::partialActivationFactor() const
{
    return m_factor;
}

void HeapCell::setPartialActivationFactor(qreal factor)
{
    if (m_factor != factor) {
        m_factor = factor;
        moveContent();
        Q_EMIT partialActivationFactorChanged();
    }
}

bool HeapCell::shouldLayout() const
{
    return m_should;
}

void HeapCell::setShouldLayout(bool should)
{
    if (m_should == should) {
        return;
    }
    m_should = should;
    if (m_layout) {
        should ? m_layout->add(*this) : m_layout->remove(*this);
    }
    Q_EMIT shouldLayoutChanged();
}

void HeapCell::setOffset(const QPointF &offset)
{
    if (m_offset != offset) {
        m_offset = offset;
        moveContent();
        Q_EMIT offsetChanged();
    }
}

qreal HeapCell::offsetX() const
{
    return m_offset.x();
}

void HeapCell::setOffsetX(qreal x)
{
    setOffset({x, m_offset.y()});
}

qreal HeapCell::offsetY() const
{
    return m_offset.y();
}

void HeapCell::setOffsetY(qreal y)
{
    setOffset({m_offset.x(), y});
}

void HeapCell::setNatural(const QRectF &natural)
{
    if (m_natural != natural) {
        m_natural = natural;
        if (m_layout) {
            m_layout->polish();
        }
        Q_EMIT naturalChanged();
    }
}

QRectF HeapCell::natural() const
{
    return m_natural;
}

qreal HeapCell::naturalX() const
{
    return m_natural.x();
}

void HeapCell::setNaturalX(qreal x)
{
    setNatural({x, m_natural.y(), m_natural.width(), m_natural.height()});
}

qreal HeapCell::naturalY() const
{
    return m_natural.y();
}

void HeapCell::setNaturalY(qreal y)
{
    setNatural({m_natural.x(), y, m_natural.width(), m_natural.height()});
}

qreal HeapCell::naturalWidth() const
{
    return m_natural.width();
}

void HeapCell::setNaturalWidth(qreal width)
{
    setNatural({m_natural.x(), m_natural.y(), width, m_natural.height()});
}

qreal HeapCell::naturalHeight() const
{
    return m_natural.height();
}

void HeapCell::setNaturalHeight(qreal height)
{
    setNatural({m_natural.x(), m_natural.y(), m_natural.width(), height});
}

QString HeapCell::persistentKey() const
{
    return m_key;
}

void HeapCell::setPersistentKey(const QString &key)
{
    if (m_key != key) {
        m_key = key;
        if (m_layout) {
            m_layout->polish();
        }
        Q_EMIT persistentKeyChanged();
    }
}

qreal HeapCell::bottomMargin() const
{
    return m_bottom;
}

void HeapCell::setBottomMargin(qreal margin)
{
    if (m_bottom != margin) {
        m_bottom = margin;
        Q_EMIT bottomMarginChanged();
    }
}

void HeapCell::place(const QRectF &room, bool animated)
{
    const QRectF inner = room.adjusted(0, 0, 0, -m_bottom);
    const QRectF target = inner.isValid() ? inner : room;
    if (m_natural.isEmpty()) {
        return;
    }
    const QSizeF fitting = m_natural.size().scaled(target.size(), Qt::KeepAspectRatio);
    QRectF at(QPointF(), fitting);
    at.moveCenter(target.center());
    if (animated) {
        setProperty("x", at.x());
        setProperty("y", at.y());
        setProperty("width", at.width());
        setProperty("height", at.height());
    } else {
        setPosition(at.topLeft());
        setSize(at.size());
    }
}

void HeapCell::componentComplete()
{
    QQuickItem::componentComplete();
    followParents();
}

void HeapCell::geometryChange(const QRectF &now, const QRectF &before)
{
    moveContent();
    QQuickItem::geometryChange(now, before);
}

void HeapCell::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && m_content) {
        m_content->setVisible(isVisible());
    } else if (change == ItemParentHasChanged) {
        followParents();
    }
}

void HeapCell::followParents()
{
    for (const auto &parent : std::exchange(m_parents, {})) {
        disconnect(parent);
    }
    for (const QQuickItem *parent = parentItem(); parent; parent = parent->parentItem()) {
        m_parents.append(connect(parent, &QQuickItem::xChanged, this, &HeapCell::moveContent));
        m_parents.append(connect(parent, &QQuickItem::yChanged, this, &HeapCell::moveContent));
        m_parents.append(connect(parent, &QQuickItem::parentChanged, this, &HeapCell::followParents));
    }
    moveContent();
}

void HeapCell::moveContent()
{
    if (!m_content) {
        return;
    }
    const QRectF settled = mapRectToItem(m_content->parentItem(), QRectF(QPointF(), size()));
    const QRectF start = m_natural.translated(m_offset);
    const auto between = [this](qreal from, qreal to) {
        return to * m_factor + from * (1 - m_factor);
    };
    m_content->setPosition({between(start.x(), settled.x()), between(start.y(), settled.y())});
    m_content->setSize({between(start.width(), settled.width()), between(start.height(), settled.height())});
}

void registerHeap(QQmlEngine &engine)
{
    static OwnModule interceptor;
    for (const QString &root : engine.importPathList()) {
        const QString file = root + folder + QStringLiteral("WindowHeap");
        if (QFile::exists(file + QStringLiteral(".qml"))) {
            engine.addUrlInterceptor(&interceptor);
            qmlRegisterType(QUrl::fromLocalFile(file + QStringLiteral(".qml")), module, 1, 0, "WindowHeap");
            qmlRegisterType(QUrl::fromLocalFile(file + QStringLiteral("Delegate.qml")), module, 1, 0, "WindowHeapDelegate");
            break;
        }
    }
    qmlRegisterType<HeapLayout>(module, 1, 0, "ExpoLayout");
    qmlRegisterType<HeapCell>(module, 1, 0, "ExpoCell");
}
}
