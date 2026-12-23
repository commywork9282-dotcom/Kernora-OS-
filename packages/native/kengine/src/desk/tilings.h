// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "stage.h"
#include "tiles.h"

#include <QTimer>

#include <map>
#include <memory>

namespace desk
{
class Tilings final : public QObject
{
    Q_OBJECT

public:
    explicit Tilings(KWin::Stage &stage);
    ~Tilings() override;
    static Tilings *get();

    KWin::TileManager *of(const KWin::Output *output) const;
    void put(KWin::Window &window, KWin::Tile *tile);
    void step(KWin::Window &window, Qt::Edge edge);

private:
    struct Place {
        KWin::TileManager tiles;
        QTimer saving;
        QString code;
        bool stale = true;
    };

    void add(KWin::Output *output);
    void arrange();
    void save(Place &place);
    void flushLater();
    void flush();
    KWin::Tile *tile(uint32_t number) const;

    KWin::Stage &m_stage;
    std::map<const KWin::Output *, std::unique_ptr<Place>> m_places;
    QList<std::pair<QPointer<KWin::Window>, uint32_t>> m_sent;
    bool m_flushing = false;
};
}
