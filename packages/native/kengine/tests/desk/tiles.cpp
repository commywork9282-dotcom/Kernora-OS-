// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"

#include "tiles.h"

#include <QCoreApplication>

namespace KWin
{
class Window : public QObject
{
};
}

namespace
{
using KWin::Tile;
using KWin::TileManager;
using Direction = Tile::LayoutDirection;

struct Board {
    explicit Board(const QByteArray &layout = {}, qreal padding = 4)
    {
        manager.setPlace({100, 0, 1000, 800}, {100, 40, 1000, 760});
        manager.read(layout, padding);
        QObject::connect(&manager, &TileManager::windowSent, &manager, [this](KWin::Window *window, Tile *next) {
            for (Tile *tile : manager.leaves()) {
                tile->removeWindow(*window);
            }
            home = next;
            if (next) {
                next->addWindow(*window);
            }
        });
    }
    Tile &operator[](qsizetype at) const
    {
        return *manager.leaves().at(at);
    }
    QList<QRectF> shares() const
    {
        QList<QRectF> result;
        for (const Tile *tile : manager.leaves()) {
            result.append(tile->relativeGeometry());
        }
        return result;
    }
    TileManager manager;
    Tile *home = nullptr;
};

const QByteArray nested = R"({"layoutDirection":"horizontal","tiles":[{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.4},{"width":0.6}]})";
}

CASE("a screen without stored tiles has three columns")
{
    for (const QByteArray &stored : {QByteArray(), QByteArray("{\"tiles\":[")}) {
        const Board board(stored, 9);
        CHECK(board.shares() == QList<QRectF>({{0, 0, 0.25, 1}, {0.25, 0, 0.5, 1}, {0.75, 0, 0.25, 1}}));
        CHECK(board.manager.rootTile()->padding() == 4);
        CHECK(board.manager.layout() == R"({"layoutDirection":"horizontal","tiles":[{"width":0.25},{"width":0.5},{"width":0.25}]})");
    }
    CHECK(Board("{}").manager.leaves().isEmpty());
}

CASE("stored tiles come back the same")
{
    const Board board(nested, 6);
    CHECK(board.shares() == QList<QRectF>({{0, 0, 0.4, 0.5}, {0, 0.5, 0.4, 0.5}, {0.4, 0, 0.6, 1}}));
    CHECK(board.manager.rootTile()->padding() == 6 && board[2].padding() == 6);
    CHECK(board.manager.layout() == nested);
    const QByteArray loose = R"({"layoutDirection":"floating","tiles":[{"height":0.25,"width":0.5,"x":0.125,"y":0.25},{"height":0.5,"width":0.25,"x":0.5,"y":0.5}]})";
    CHECK(Board(loose).manager.layout() == loose);
    CHECK(Board(R"({"layoutDirection":"horizontal","tiles":[{"width":0.25},{"width":0.25}]})").shares() == QList<QRectF>({{0, 0, 0.25, 1}, {0.25, 0, 0.75, 1}}));
}

CASE("a window in a tile keeps the whole padding to the edges of the screen and half of it to other tiles")
{
    const Board board;
    CHECK(board[0].absoluteGeometry() == QRectF(100, 0, 250, 800) && board[1].absoluteGeometryInScreen() == QRectF(250, 0, 500, 800));
    CHECK(board[0].windowGeometry() == QRectF(104, 44, 244, 752));
    CHECK(board[1].windowGeometry() == QRectF(352, 44, 496, 752));
    CHECK(board[0].pulls() == 4 && board[1].pulls() == 5 && board[2].pulls() == 1);
    CHECK(board[0].anchors() == 0);
    board.manager.rootTile()->setPadding(0);
    CHECK(board[0].windowGeometry() == QRectF(100, 40, 250, 760) && board[0].anchors() == 11 && board[1].anchors() == 10 && board[2].anchors() == 14);
}

CASE("a tile that grows takes the room of its neighbour, which never gets too small")
{
    const Board board;
    board[0].resizeByPixels(100, Qt::RightEdge);
    CHECK(board.shares() == QList<QRectF>({{0, 0, 0.35, 1}, {0.35, 0, 0.4, 1}, {0.75, 0, 0.25, 1}}));
    board[0].resizeByPixels(300, Qt::RightEdge);
    CHECK(board[0].relativeGeometry() == QRectF(0, 0, 0.35, 1));
    board[0].resizeByPixels(20, Qt::BottomEdge);
    CHECK(board[0].relativeGeometry() == QRectF(0, 0, 0.35, 1));
    board[1].pull(4, {700, 300});
    CHECK(board[1].relativeGeometry() == QRectF(0.35, 0, 0.254, 1) && board[2].relativeGeometry() == QRectF(0.604, 0, 0.396, 1));
}

CASE("a column with rows inside gives its neighbours to every row")
{
    const Board board(nested);
    CHECK(board[0].leafBeside(Qt::RightEdge) == &board[2] && board[1].leafBeside(Qt::TopEdge) == &board[0]);
    CHECK(board[2].leafBeside(Qt::LeftEdge) == &board[0] && !board[2].leafBeside(Qt::RightEdge) && !board[0].leafBeside(Qt::TopEdge));
    board[1].resizeByPixels(100, Qt::RightEdge);
    CHECK(board.shares() == QList<QRectF>({{0, 0, 0.5, 0.5}, {0, 0.5, 0.5, 0.5}, {0.5, 0, 0.5, 1}}));
}

CASE("tiles are split beside each other or into a layout of their own, and the last one of a layout gives it up")
{
    const Board board;
    QAbstractItemModel &model = *board.manager.model();
    CHECK(model.rowCount() == 3 && model.roleNames().value(Qt::UserRole + 1) == "tile");
    CHECK(board[0].split(Direction::Horizontal).size() == 2);
    CHECK(model.rowCount() == 4 && board[1].relativeGeometry() == QRectF(0.125, 0, 0.125, 1).united({0.125, 0, 0.15, 1}));
    board[3].split(Direction::Vertical);
    CHECK(board.manager.leaves().size() == 5 && model.rowCount() == 4 && model.rowCount(model.index(3, 0)) == 2);
    CHECK(model.index(1, 0, model.index(3, 0)).data(Qt::UserRole + 1).value<Tile *>() == &board[4]);
    CHECK(model.parent(model.index(1, 0, model.index(3, 0))) == model.index(3, 0) && board[4].row() == 1);
    Tile *layout = board[4].parentTile();
    CHECK(layout->isLayout() && layout->canBeRemoved() && !board.manager.rootTile()->canBeRemoved());
    board[4].remove();
    CHECK(board.manager.leaves().size() == 4 && !layout->isLayout() && &board[3] == layout);
    while (!board.manager.leaves().isEmpty()) {
        board[0].remove();
    }
    CHECK(model.rowCount() == 0);
    board.manager.rootTile()->split(Direction::Horizontal);
    board[0].setRelativeGeometry({0, 0, 0.4, 1});
    CHECK(board.shares() == QList<QRectF>({{0, 0, 0.4, 1}, {0.4, 0, 0.6, 1}}));
}

CASE("a floating tile moves freely inside its layout")
{
    const Board board;
    Tile &made = *board[1].split(Direction::Floating).first();
    CHECK(made.relativeGeometry() == QRectF(0.3, 0.05, 0.3, 0.25) && made.pulls() == 15);
    made.moveByPixels({100, 80});
    CHECK(made.relativeGeometry() == QRectF(0.4, 0.15, 0.3, 0.25));
    made.moveByPixels({200, 0});
    CHECK(made.relativeGeometry() == QRectF(0.6, 0.15, 0.15, 0.25));
    board[0].moveByPixels({100, 80});
    CHECK(board[0].relativeGeometry() == QRectF(0, 0, 0.25, 1));
}

CASE("the windows of a tile that goes away move to the one in its place")
{
    Board board;
    KWin::Window window;
    board[1].addWindow(window);
    CHECK(board.manager.tileAt({500, 300}) == &board[1] && board.manager.tileAt({100, 0}) == &board[0] && board.manager.tileAt({350, 0}) == &board[1] && board.manager.tileAt({9000, 0}) == &board[2]);
    Tile *first = &board[0];
    board[1].remove();
    CHECK(board.home == &board[1] && board[1].windows() == QList<KWin::Window *>{&window} && &board[0] == first);
    board[1].split(Direction::Vertical);
    CHECK(board.home == &board[1] && board.home->row() == 0);
    board.home->parentTile()->remove();
    CHECK(board.home == nullptr && board.manager.leaves().isEmpty());
}

int main(int count, char *words[])
{
    const QCoreApplication application(count, words);
    return check::run(count, words);
}
