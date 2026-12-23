// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractItemModel>
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QRectF>

#include <functional>
#include <memory>

namespace KWin
{
class TileManager;
class Window;

class Tile final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QRectF relativeGeometry READ relativeGeometry WRITE setRelativeGeometry NOTIFY relativeGeometryChanged)
    Q_PROPERTY(QRectF absoluteGeometry READ absoluteGeometry NOTIFY absoluteGeometryChanged)
    Q_PROPERTY(QRectF absoluteGeometryInScreen READ absoluteGeometryInScreen NOTIFY absoluteGeometryChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(int positionInLayout READ row NOTIFY rowChanged)
    Q_PROPERTY(KWin::Tile *parent READ parentTile CONSTANT)
    Q_PROPERTY(QList<KWin::Tile *> tiles READ tiles NOTIFY tilesChanged)
    Q_PROPERTY(QList<KWin::Window *> windows READ windows NOTIFY windowsChanged)
    Q_PROPERTY(bool isLayout READ isLayout NOTIFY isLayoutChanged)
    Q_PROPERTY(bool canBeRemoved READ canBeRemoved CONSTANT)
    Q_PROPERTY(KWin::Tile::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)

public:
    enum class LayoutDirection {
        Floating,
        Horizontal,
        Vertical,
    };
    Q_ENUM(LayoutDirection)

    uint32_t number() const;
    QRectF relativeGeometry() const;
    void setRelativeGeometry(const QRectF &share);
    QRectF absoluteGeometry() const;
    QRectF absoluteGeometryInScreen() const;
    QRectF windowGeometry() const;
    QMarginsF gaps() const;
    uint32_t pulls() const;
    uint32_t anchors() const;
    qreal padding() const;
    void setPadding(qreal padding);
    int row() const;
    Tile *parentTile() const;
    const QList<Tile *> &tiles() const;
    QList<Window *> windows() const;
    bool isLayout() const;
    bool canBeRemoved() const;
    LayoutDirection layoutDirection() const;
    void setLayoutDirection(LayoutDirection direction);

    void addWindow(Window &window);
    void removeWindow(Window &window);
    void pull(uint32_t edges, QPoint pointer);
    Tile *beside(Qt::Edge edge) const;
    Tile *leafBeside(Qt::Edge edge) const;

    Q_INVOKABLE QList<KWin::Tile *> split(KWin::Tile::LayoutDirection direction);
    Q_INVOKABLE void remove();
    Q_INVOKABLE void moveByPixels(const QPointF &way);
    Q_INVOKABLE void resizeByPixels(qreal way, Qt::Edge edge);

Q_SIGNALS:
    void relativeGeometryChanged();
    void absoluteGeometryChanged();
    void windowGeometryChanged();
    void paddingChanged(qreal padding);
    void rowChanged(int row);
    void tilesChanged();
    void windowsChanged();
    void windowAdded(KWin::Window *window);
    void windowRemoved(KWin::Window *window);
    void isLayoutChanged(bool layout);
    void layoutDirectionChanged(KWin::Tile::LayoutDirection direction);

private:
    friend class TileManager;
    Tile(TileManager &manager, Tile *parent);

    Tile *addTile(const QRectF &share, LayoutDirection direction, qsizetype position);
    void place(const QRectF &share);
    void rehouse();

    TileManager &m_manager;
    Tile *m_parent;
    uint32_t m_number;
    QRectF m_share;
    qreal m_padding;
    LayoutDirection m_direction = LayoutDirection::Floating;
    QList<Tile *> m_tiles;
    QList<Window *> m_windows;
    bool m_held = true;
};

class TileManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(KWin::Tile *rootTile READ rootTile CONSTANT)
    Q_PROPERTY(QAbstractItemModel *model READ model CONSTANT)

public:
    explicit TileManager(QObject *parent = nullptr);
    ~TileManager() override;

    Tile *rootTile() const;
    QAbstractItemModel *model() const;
    QList<Tile *> leaves() const;
    Tile *tileAt(const QPointF &point) const;
    Q_INVOKABLE KWin::Tile *bestTileForPosition(qreal x, qreal y) const;

    QRectF area() const;
    QRectF room() const;
    void setPlace(const QRectF &area, const QRectF &room);
    void read(const QByteArray &layout, qreal padding);
    QByteArray layout() const;

Q_SIGNALS:
    void tileRemoved(KWin::Tile *tile);
    void arranged();
    void modified();
    void windowSent(KWin::Window *window, KWin::Tile *tile);

private:
    friend class Tile;
    class Model;

    void readTiles(const QJsonArray &tiles, QRectF free, Tile &into);
    static QJsonObject write(const Tile &tile);

    QRectF m_area{0, 0, 1, 1};
    QRectF m_room{0, 0, 1, 1};
    std::unique_ptr<Model> m_model;
    std::unique_ptr<Tile> m_root;
};
}
