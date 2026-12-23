// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tiles.h"

#include <QJsonDocument>

#include <algorithm>
#include <cmath>
#include <limits>

namespace KWin
{
namespace
{
using Direction = Tile::LayoutDirection;

constexpr qreal least = 0.15;
constexpr qreal usualPadding = 4;
constexpr Qt::Edge everyEdge[] = {Qt::LeftEdge, Qt::TopEdge, Qt::RightEdge, Qt::BottomEdge};
constexpr std::pair<Qt::Edge, uint32_t> edgeBits[] = {{Qt::LeftEdge, 1}, {Qt::TopEdge, 2}, {Qt::RightEdge, 4}, {Qt::BottomEdge, 8}};
const QString tilesKey = QStringLiteral("tiles");
const QString directionKey = QStringLiteral("layoutDirection");
const QString horizontal = QStringLiteral("horizontal");
const QString vertical = QStringLiteral("vertical");
const QString floating = QStringLiteral("floating");

bool begins(Qt::Edge edge)
{
    return edge == Qt::LeftEdge || edge == Qt::TopEdge;
}

bool lies(Qt::Edge edge)
{
    return edge == Qt::LeftEdge || edge == Qt::RightEdge;
}

qreal edgeOf(const QRectF &rect, Qt::Edge edge)
{
    return edge == Qt::LeftEdge ? rect.left() : edge == Qt::TopEdge ? rect.top() : edge == Qt::RightEdge ? rect.right() : rect.bottom();
}

void setEdge(QRectF &rect, Qt::Edge edge, qreal value)
{
    switch (edge) {
    case Qt::LeftEdge:
        rect.setLeft(value);
        break;
    case Qt::TopEdge:
        rect.setTop(value);
        break;
    case Qt::RightEdge:
        rect.setRight(value);
        break;
    case Qt::BottomEdge:
        rect.setBottom(value);
        break;
    }
}

Qt::Edge across(Qt::Edge edge)
{
    return edge == Qt::LeftEdge ? Qt::RightEdge : edge == Qt::RightEdge ? Qt::LeftEdge : edge == Qt::TopEdge ? Qt::BottomEdge : Qt::TopEdge;
}

QRectF atLeast(QRectF rect)
{
    rect.setSize(rect.size().expandedTo({least, least}));
    return rect;
}

QRectF kept(QRectF rect, const QRectF &inside)
{
    rect.setLeft(std::max(rect.left(), inside.left()));
    rect.setTop(std::max(rect.top(), inside.top()));
    rect.setRight(std::min(rect.right(), inside.right()));
    rect.setBottom(std::min(rect.bottom(), inside.bottom()));
    return rect;
}

std::pair<QRectF, QRectF> halves(QRectF first, Direction direction)
{
    if (direction == Direction::Horizontal) {
        first.setWidth(first.width() / 2);
        return {first, first.translated(first.width(), 0)};
    }
    first.setHeight(first.height() / 2);
    return {first, first.translated(0, first.height())};
}

Direction directionOf(const QString &name)
{
    return name == horizontal ? Direction::Horizontal : name == vertical ? Direction::Vertical : Direction::Floating;
}

bool holds(const QRectF &rect, const QPointF &point)
{
    return point.x() >= rect.left() && point.x() < rect.right() && point.y() >= rect.top() && point.y() < rect.bottom();
}

uint32_t nextNumber()
{
    static uint32_t last = 0;
    return ++last;
}
}

class TileManager::Model final : public QAbstractItemModel
{
public:
    explicit Model(const TileManager &manager)
        : m_manager(manager)
    {
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return {{Qt::UserRole + 1, "tile"}};
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        return index.isValid() && role == Qt::UserRole + 1 ? QVariant::fromValue(tileOf(index)) : QVariant();
    }
    QModelIndex index(int row, int column, const QModelIndex &parent) const override
    {
        return hasIndex(row, column, parent) ? createIndex(row, column, tileOf(parent)->tiles().at(row)) : QModelIndex();
    }
    QModelIndex parent(const QModelIndex &index) const override
    {
        return index.isValid() ? indexOf(tileOf(index)->parentTile()) : QModelIndex();
    }
    int rowCount(const QModelIndex &parent) const override
    {
        return parent.column() > 0 ? 0 : static_cast<int>(tileOf(parent)->tiles().size());
    }
    int columnCount(const QModelIndex &) const override
    {
        return 1;
    }

    void change(Tile &parent, qsizetype row, bool adds, const std::function<void()> &run)
    {
        const int at = static_cast<int>(row);
        adds ? beginInsertRows(indexOf(&parent), at, at) : beginRemoveRows(indexOf(&parent), at, at);
        run();
        adds ? endInsertRows() : endRemoveRows();
    }

private:
    Tile *tileOf(const QModelIndex &index) const
    {
        return index.isValid() ? static_cast<Tile *>(index.internalPointer()) : m_manager.rootTile();
    }
    QModelIndex indexOf(Tile *tile) const
    {
        return !tile || tile == m_manager.rootTile() ? QModelIndex() : createIndex(tile->row(), 0, tile);
    }

    const TileManager &m_manager;
};

Tile::Tile(TileManager &manager, Tile *parent)
    : QObject(parent ? static_cast<QObject *>(parent) : &manager)
    , m_manager(manager)
    , m_parent(parent)
    , m_number(nextNumber())
    , m_padding(parent ? parent->m_padding : usualPadding)
{
}

uint32_t Tile::number() const
{
    return m_number;
}

QRectF Tile::relativeGeometry() const
{
    return m_share;
}

void Tile::setRelativeGeometry(const QRectF &share)
{
    if (m_share == share) {
        return;
    }
    QRectF now = atLeast(share.intersected({0, 0, 1, 1}));
    if (now.right() > 1 || now.bottom() > 1) {
        return;
    }
    if (m_parent && m_parent->m_direction == Direction::Floating) {
        now = share.intersected(m_parent->m_share);
    } else if (m_parent && !m_held) {
        m_held = true;
        for (const Qt::Edge edge : everyEdge) {
            if (edgeOf(now, edge) == edgeOf(m_share, edge)) {
                continue;
            }
            Tile *next = beside(edge);
            if (!next) {
                setEdge(now, edge, begins(edge) ? 0 : 1);
                continue;
            }
            QRectF its = next->m_share;
            setEdge(its, across(edge), edgeOf(now, edge));
            if ((lies(edge) ? its.width() : its.height()) <= least) {
                m_held = false;
                return;
            }
            next->setRelativeGeometry(its);
            setEdge(now, edge, edgeOf(next->m_share, across(edge)));
        }
        m_held = false;
    }
    for (Tile *tile : std::as_const(m_tiles)) {
        QRectF part = tile->m_share.intersected(now);
        if (m_direction == Direction::Horizontal) {
            part.setTop(now.top());
            part.setBottom(now.bottom());
        } else if (m_direction == Direction::Vertical) {
            part.setLeft(now.left());
            part.setRight(now.right());
        }
        tile->setRelativeGeometry(part);
    }
    if (!m_tiles.isEmpty() && m_direction != Direction::Floating) {
        const Qt::Edge start = m_direction == Direction::Horizontal ? Qt::LeftEdge : Qt::TopEdge;
        QRectF first = m_tiles.first()->m_share;
        setEdge(first, start, edgeOf(now, start));
        m_tiles.first()->setRelativeGeometry(first);
        if (!m_held) {
            QRectF last = m_tiles.last()->m_share;
            last.setBottomRight(now.bottomRight());
            m_tiles.last()->setRelativeGeometry(last);
        }
    }
    place(now);
    if (m_parent) {
        Q_EMIT m_manager.modified();
    }
    m_held = false;
}

void Tile::place(const QRectF &share)
{
    const QRectF now = atLeast(share);
    if (m_share == now) {
        return;
    }
    m_share = now;
    Q_EMIT relativeGeometryChanged();
    Q_EMIT absoluteGeometryChanged();
    Q_EMIT windowGeometryChanged();
    Q_EMIT m_manager.arranged();
}

QRectF Tile::absoluteGeometry() const
{
    const QRectF area = m_manager.area();
    return {std::round(area.x() + m_share.x() * area.width()), std::round(area.y() + m_share.y() * area.height()), std::round(m_share.width() * area.width()),
            std::round(m_share.height() * area.height())};
}

QRectF Tile::absoluteGeometryInScreen() const
{
    const QSizeF area = m_manager.area().size();
    return {std::round(m_share.x() * area.width()), std::round(m_share.y() * area.height()), std::round(m_share.width() * area.width()), std::round(m_share.height() * area.height())};
}

QMarginsF Tile::gaps() const
{
    const auto gap = [this](bool inner) {
        return inner ? m_padding / 2 : m_padding;
    };
    return {gap(m_share.left() > 0), gap(m_share.top() > 0), gap(m_share.right() < 1), gap(m_share.bottom() < 1)};
}

QRectF Tile::windowGeometry() const
{
    return absoluteGeometry().intersected(m_manager.room()) - gaps();
}

uint32_t Tile::pulls() const
{
    uint32_t result = 0;
    for (const auto &[edge, bit] : edgeBits) {
        const qreal at = edgeOf(m_share, edge);
        if (m_direction == Direction::Floating || (begins(edge) ? at > 0 : at < 1)) {
            result |= bit;
        }
    }
    return m_parent ? result : 0;
}

uint32_t Tile::anchors() const
{
    uint32_t result = 0;
    for (const auto &[edge, bit] : edgeBits) {
        if (m_padding <= 0 && qFuzzyCompare(edgeOf(m_share, edge), begins(edge) ? 0.0 : 1.0)) {
            result |= bit;
        }
    }
    return result;
}

qreal Tile::padding() const
{
    return m_padding;
}

void Tile::setPadding(qreal padding)
{
    if (m_padding == padding || !std::isfinite(padding) || padding < 0) {
        return;
    }
    m_padding = padding;
    for (Tile *tile : std::as_const(m_tiles)) {
        tile->setPadding(padding);
    }
    Q_EMIT paddingChanged(padding);
    Q_EMIT windowGeometryChanged();
    if (!m_parent) {
        Q_EMIT m_manager.arranged();
        Q_EMIT m_manager.modified();
    }
}

int Tile::row() const
{
    return m_parent ? static_cast<int>(m_parent->m_tiles.indexOf(this)) : -1;
}

Tile *Tile::parentTile() const
{
    return m_parent;
}

const QList<Tile *> &Tile::tiles() const
{
    return m_tiles;
}

QList<Window *> Tile::windows() const
{
    return m_windows;
}

bool Tile::isLayout() const
{
    return !m_parent || !m_tiles.isEmpty();
}

bool Tile::canBeRemoved() const
{
    return m_parent;
}

Tile::LayoutDirection Tile::layoutDirection() const
{
    return m_direction;
}

void Tile::setLayoutDirection(LayoutDirection direction)
{
    if (m_direction != direction) {
        m_direction = direction;
        Q_EMIT layoutDirectionChanged(direction);
        Q_EMIT m_manager.arranged();
    }
}

void Tile::addWindow(Window &window)
{
    if (!m_windows.contains(&window)) {
        m_windows.append(&window);
        Q_EMIT windowAdded(&window);
        Q_EMIT windowsChanged();
    }
}

void Tile::removeWindow(Window &window)
{
    if (m_windows.removeOne(&window)) {
        Q_EMIT windowRemoved(&window);
        Q_EMIT windowsChanged();
    }
}

void Tile::rehouse()
{
    for (Tile *tile : std::as_const(m_tiles)) {
        tile->rehouse();
    }
    if (!m_windows.isEmpty()) {
        Tile *next = m_manager.tileAt(windowGeometry().center());
        for (Window *window : QList(m_windows)) {
            Q_EMIT m_manager.windowSent(window, next);
        }
    }
}

void Tile::pull(uint32_t edges, QPoint pointer)
{
    const QRectF area = m_manager.area();
    if (!m_parent || area.isEmpty()) {
        return;
    }
    QRectF next = m_share;
    for (const auto &[edge, bit] : edgeBits) {
        if (!(edges & bit)) {
            continue;
        }
        const qreal length = lies(edge) ? area.width() : area.height();
        const qreal at = (lies(edge) ? pointer.x() - area.x() : pointer.y() - area.y()) / length;
        setEdge(next, edge, begins(edge) ? at - m_padding / length : at + m_padding / length);
    }
    setRelativeGeometry(next);
}

Tile *Tile::beside(Qt::Edge edge) const
{
    for (const Tile *tile = this; tile->m_parent; tile = tile->m_parent) {
        if (lies(edge) == (tile->m_parent->m_direction != Direction::Vertical)) {
            if (Tile *next = tile->m_parent->m_tiles.value(tile->row() + (begins(edge) ? -1 : 1))) {
                return next;
            }
        }
    }
    return nullptr;
}

Tile *Tile::leafBeside(Qt::Edge edge) const
{
    Tile *tile = beside(edge);
    while (tile && !tile->m_tiles.isEmpty()) {
        tile = tile->m_tiles.first();
    }
    return tile;
}

Tile *Tile::addTile(const QRectF &share, LayoutDirection direction, qsizetype position)
{
    auto *tile = new Tile(m_manager, this);
    tile->setRelativeGeometry(share);
    tile->m_direction = direction;
    const bool first = m_tiles.isEmpty();
    const qsizetype row = std::clamp<qsizetype>(position, 0, m_tiles.size());
    m_manager.m_model->change(*this, row, true, [&] {
        m_tiles.insert(row, tile);
    });
    if (first) {
        Q_EMIT isLayoutChanged(true);
        rehouse();
    }
    Q_EMIT tilesChanged();
    Q_EMIT m_manager.arranged();
    return tile;
}

QList<Tile *> Tile::split(LayoutDirection direction)
{
    const bool beside = m_parent && (m_parent->m_tiles.size() < 2 || m_parent->m_direction == direction);
    setLayoutDirection(direction);
    if (direction == Direction::Floating) {
        if (beside) {
            const QRectF next(m_share.left() + 0.1, m_share.top() + 0.1, 0.3, 0.2);
            return {this, m_parent->addTile(kept(next, m_parent->m_share), direction, row() + 1)};
        }
        const QRectF from = m_tiles.isEmpty() ? m_share : m_tiles.last()->m_share;
        const QRectF next(from.left() + 0.05, from.top() + 0.05, 0.3, 0.25);
        return {addTile(kept(next, m_share), direction, m_tiles.size())};
    }
    const auto [first, second] = halves(m_share, direction);
    if (beside) {
        place(first);
        return {this, m_parent->addTile(second, direction, row() + 1)};
    }
    Tile *one = addTile(first, direction, m_tiles.size());
    return {one, addTile(second, direction, m_tiles.size())};
}

void Tile::remove()
{
    if (!m_parent || row() < 0) {
        return;
    }
    Tile *around = m_parent;
    const int at = row();
    Tile *before = around->m_tiles.value(at - 1);
    Tile *after = around->m_tiles.value(at + 1);
    m_manager.m_model->change(*around, at, false, [&] {
        around->m_tiles.removeAt(at);
        m_parent = nullptr;
    });
    if (around->m_tiles.isEmpty()) {
        Q_EMIT around->isLayoutChanged(false);
    }
    for (qsizetype i = at; i < around->m_tiles.size(); ++i) {
        Q_EMIT around->m_tiles[i]->rowChanged(static_cast<int>(i));
    }
    Q_EMIT around->tilesChanged();
    Q_EMIT m_manager.tileRemoved(this);
    if (around->m_direction != Direction::Floating) {
        const bool lying = around->m_direction == Direction::Horizontal;
        const Qt::Edge end = lying ? Qt::RightEdge : Qt::BottomEdge;
        const qreal middle = lying ? m_share.center().x() : m_share.center().y();
        if (before) {
            QRectF share = before->m_share;
            setEdge(share, end, after ? middle : edgeOf(m_share, end));
            before->setRelativeGeometry(share);
        }
        if (after) {
            QRectF share = after->m_share;
            setEdge(share, across(end), before ? middle : edgeOf(m_share, across(end)));
            after->setRelativeGeometry(share);
        }
        if (around->m_tiles.size() == 1 && around->m_tiles.first()->m_tiles.isEmpty()) {
            around->m_tiles.first()->remove();
        }
    }
    rehouse();
    Q_EMIT m_manager.arranged();
    deleteLater();
}

void Tile::moveByPixels(const QPointF &way)
{
    const QSizeF area = m_manager.area().size();
    if (m_parent && m_parent->m_direction == Direction::Floating && !area.isEmpty()) {
        setRelativeGeometry(m_share.translated(way.x() / std::round(area.width()), way.y() / std::round(area.height())));
    }
}

void Tile::resizeByPixels(qreal way, Qt::Edge edge)
{
    const QSizeF area = m_manager.area().size();
    if (m_parent && !area.isEmpty()) {
        QRectF next = m_share;
        setEdge(next, edge, edgeOf(next, edge) + way / (lies(edge) ? area.width() : area.height()));
        setRelativeGeometry(next);
    }
}

TileManager::TileManager(QObject *parent)
    : QObject(parent)
    , m_model(std::make_unique<Model>(*this))
    , m_root(new Tile(*this, nullptr))
{
    m_root->setRelativeGeometry({0, 0, 1, 1});
}

TileManager::~TileManager()
{
    disconnect();
}

Tile *TileManager::rootTile() const
{
    return m_root.get();
}

QAbstractItemModel *TileManager::model() const
{
    return m_model.get();
}

QList<Tile *> TileManager::leaves() const
{
    QList<Tile *> result;
    const auto visit = [&result](const auto &self, const Tile &tile) -> void {
        for (Tile *each : tile.tiles()) {
            if (each->tiles().isEmpty()) {
                result.append(each);
            }
            self(self, *each);
        }
    };
    visit(visit, *m_root);
    return result;
}

Tile *TileManager::tileAt(const QPointF &point) const
{
    Tile *best = nullptr;
    qreal nearest = std::numeric_limits<qreal>::max();
    for (Tile *tile : leaves()) {
        const QRectF place = tile->absoluteGeometry();
        const qreal away = (place.center() - point).manhattanLength() + (holds(place, point) ? 0 : m_area.width());
        if (away < nearest) {
            nearest = away;
            best = tile;
        }
    }
    return best;
}

Tile *TileManager::bestTileForPosition(qreal x, qreal y) const
{
    return tileAt({x, y});
}

QRectF TileManager::area() const
{
    return m_area;
}

QRectF TileManager::room() const
{
    return m_room;
}

void TileManager::setPlace(const QRectF &area, const QRectF &room)
{
    if (area == m_area && room == m_room) {
        return;
    }
    const bool moved = std::exchange(m_area, area) != area;
    m_room = room;
    if (moved) {
        const auto tell = [](const auto &self, Tile &tile) -> void {
            Q_EMIT tile.absoluteGeometryChanged();
            for (Tile *each : tile.tiles()) {
                self(self, *each);
            }
        };
        tell(tell, *m_root);
    }
    Q_EMIT arranged();
}

void TileManager::read(const QByteArray &layout, qreal padding)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(layout, &error);
    if (layout.isEmpty() || error.error != QJsonParseError::NoError) {
        if (!layout.isEmpty()) {
            qWarning() << "kdp-desk: the tiles of a screen cannot be read:" << error.errorString();
        }
        m_root->setLayoutDirection(Direction::Horizontal);
        m_root->split(Direction::Horizontal);
        m_root->tiles().first()->split(Direction::Horizontal);
        m_root->tiles().at(1)->setRelativeGeometry({0.25, 0, 0.5, 1});
        return;
    }
    const QJsonObject whole = document.object();
    if (const QJsonArray tiles = whole.value(tilesKey).toArray(); !tiles.isEmpty()) {
        m_root->setLayoutDirection(directionOf(whole.value(directionKey).toString()));
        readTiles(tiles, {0, 0, 1, 1}, *m_root);
    }
    m_root->setPadding(padding);
}

void TileManager::readTiles(const QJsonArray &tiles, QRectF free, Tile &into)
{
    const Direction direction = into.layoutDirection();
    for (const QJsonValue &value : tiles) {
        if (!value.isObject() || free.isEmpty()) {
            continue;
        }
        const QJsonObject each = value.toObject();
        QRectF share = free;
        if (direction == Direction::Horizontal) {
            share.setWidth(std::min(each.value(u"width").toDouble(free.width()), free.width()));
        } else if (direction == Direction::Vertical) {
            share.setHeight(std::min(each.value(u"height").toDouble(free.height()), free.height()));
        } else {
            share = {each.value(u"x").toDouble(), each.value(u"y").toDouble(), each.value(u"width").toDouble(), each.value(u"height").toDouble()};
        }
        if (share.isEmpty()) {
            continue;
        }
        Tile *made = into.addTile(share, direction, into.tiles().size());
        if (const QJsonArray inside = each.value(tilesKey).toArray(); !inside.isEmpty()) {
            made->setLayoutDirection(directionOf(each.value(directionKey).toString()));
            readTiles(inside, made->relativeGeometry(), *made);
        }
        if (direction == Direction::Horizontal) {
            free.setLeft(made->relativeGeometry().right());
        } else if (direction == Direction::Vertical) {
            free.setTop(made->relativeGeometry().bottom());
        }
    }
    if (direction != Direction::Floating && !into.tiles().isEmpty()) {
        QRectF last = into.tiles().last()->relativeGeometry();
        last.setRight(into.relativeGeometry().right());
        into.tiles().last()->setRelativeGeometry(last);
    }
}

QJsonObject TileManager::write(const Tile &tile)
{
    QJsonObject result;
    const QRectF share = tile.relativeGeometry();
    if (const Tile *around = tile.parentTile()) {
        const Direction direction = around->layoutDirection();
        if (direction == Direction::Floating) {
            result[u"x"] = share.x();
            result[u"y"] = share.y();
        }
        if (direction != Direction::Vertical) {
            result[u"width"] = share.width();
        }
        if (direction != Direction::Horizontal) {
            result[u"height"] = share.height();
        }
    }
    if (tile.isLayout()) {
        const Direction direction = tile.layoutDirection();
        result[directionKey] = direction == Direction::Horizontal ? horizontal : direction == Direction::Vertical ? vertical : floating;
        QJsonArray inside;
        for (const Tile *each : tile.tiles()) {
            inside.append(write(*each));
        }
        result[tilesKey] = inside;
    }
    return result;
}

QByteArray TileManager::layout() const
{
    return QJsonDocument(write(*m_root)).toJson(QJsonDocument::Compact);
}
}
