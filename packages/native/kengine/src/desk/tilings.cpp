// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tilings.h"

#include "window.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QJSEngine>

#include <span>

namespace desk
{
namespace
{
constexpr int saveTime = 2000;
constexpr int usualPadding = 4;
Tilings *theTilings = nullptr;

struct Record {
    uint32_t number;
    float area[4];
    float gaps[4];
    uint32_t pulls;
    uint32_t anchors;
};
static_assert(sizeof(Record) == 44);

KConfigGroup settings()
{
    return KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("Tiling"));
}
}

Tilings::Tilings(KWin::Stage &stage)
    : m_stage(stage)
{
    theTilings = this;
    connect(&stage, &KWin::Stage::outputAdded, this, &Tilings::add);
    connect(&stage, &KWin::Stage::outputRemoved, this, [this](const KWin::Output *output) {
        m_places.erase(output);
    });
    connect(&stage, &KWin::Stage::outputsChanged, this, &Tilings::arrange);
    connect(&stage.desk(), &Desk::windowRemoved, this, [](KWin::Window *window) {
        window->seat(nullptr);
    });
    connect(&stage.desk(), &Desk::tileGiven, this, [this](KWin::Window *window, uint32_t number) {
        if (KWin::Tile *given = tile(number); given || !number) {
            window->seat(given);
        }
    });
    connect(&stage.desk(), &Desk::tilePulled, this, [this](uint32_t number, uint32_t edges, const QPointF &to) {
        if (KWin::Tile *pulled = tile(number)) {
            pulled->pull(edges, {static_cast<int>(to.x()), static_cast<int>(to.y())});
        }
    });
    for (KWin::Output *output : stage.outputs()) {
        add(output);
    }
    arrange();
}

Tilings::~Tilings()
{
    theTilings = nullptr;
}

Tilings *Tilings::get()
{
    return theTilings;
}

KWin::TileManager *Tilings::of(const KWin::Output *output) const
{
    const auto at = m_places.find(output);
    return at == m_places.end() ? nullptr : &at->second->tiles;
}

KWin::Tile *Tilings::tile(uint32_t number) const
{
    for (const auto &[output, place] : m_places) {
        for (KWin::Tile *each : place->tiles.leaves()) {
            if (each->number() == number) {
                return each;
            }
        }
    }
    return nullptr;
}

void Tilings::add(KWin::Output *output)
{
    Place &place = *m_places.insert_or_assign(output, std::make_unique<Place>()).first->second;
    QJSEngine::setObjectOwnership(&place.tiles, QJSEngine::CppOwnership);
    place.code = m_stage.desk().screenCode(output->number());
    const KConfigGroup group = settings();
    place.tiles.read(group.group(place.code).readEntry("tiles", QByteArray()), group.readEntry("padding", usualPadding));
    place.saving.setSingleShot(true);
    place.saving.setInterval(saveTime);
    place.saving.start();
    connect(&place.saving, &QTimer::timeout, this, [this, &place] {
        save(place);
    });
    connect(&place.tiles, &KWin::TileManager::modified, &place.saving, qOverload<>(&QTimer::start));
    connect(&place.tiles, &KWin::TileManager::arranged, this, [this, &place] {
        place.stale = true;
        flushLater();
    });
    connect(&place.tiles, &KWin::TileManager::windowSent, this, [this](KWin::Window *window, KWin::Tile *next) {
        put(*window, next);
    });
}

void Tilings::arrange()
{
    for (const auto &[output, place] : m_places) {
        const QRectF room = m_stage.desk().roomOf(output->number());
        place->tiles.setPlace(output->exact(), room.isEmpty() ? output->exact() : room);
    }
    flushLater();
}

void Tilings::save(Place &place)
{
    KConfigGroup group = settings();
    group.writeEntry("padding", place.tiles.rootTile()->padding());
    group.group(place.code).writeEntry("tiles", place.tiles.layout());
    group.sync();
}

void Tilings::put(KWin::Window &window, KWin::Tile *tile)
{
    window.seat(tile);
    m_sent.append({&window, tile ? tile->number() : 0});
    flushLater();
}

void Tilings::step(KWin::Window &window, Qt::Edge edge)
{
    KWin::Tile *held = window.seatedIn();
    const QPointF middle = (held ? held->windowGeometry() : window.frameGeometry()).center();
    const KWin::TileManager *tiles = window.isResizable() ? of(m_stage.outputAt(middle)) : nullptr;
    KWin::Tile *best = tiles ? tiles->tileAt(middle) : nullptr;
    if (best && best == held) {
        best = best->leafBeside(edge);
    }
    if (best) {
        put(window, best);
    }
}

void Tilings::flushLater()
{
    if (!std::exchange(m_flushing, true)) {
        QMetaObject::invokeMethod(this, &Tilings::flush, Qt::QueuedConnection);
    }
}

void Tilings::flush()
{
    m_flushing = false;
    Desk &desk = m_stage.desk();
    for (const auto &[output, place] : m_places) {
        if (!std::exchange(place->stale, false)) {
            continue;
        }
        std::vector<Record> records;
        for (const KWin::Tile *each : place->tiles.leaves()) {
            const QRectF area = each->absoluteGeometry();
            const QMarginsF gaps = each->gaps();
            const auto small = [](qreal value) {
                return static_cast<float>(value);
            };
            records.push_back({each->number(), {small(area.x()), small(area.y()), small(area.width()), small(area.height())},
                               {small(gaps.left()), small(gaps.top()), small(gaps.right()), small(gaps.bottom())}, each->pulls(), each->anchors()});
        }
        kdp::desk::set_tiles(desk.channel(), desk.id(), output->number(), std::as_bytes(std::span(records)));
    }
    for (const auto &[window, number] : std::exchange(m_sent, {})) {
        if (window && !window->isDeleted()) {
            kdp::desk::put_in_tile(desk.channel(), desk.id(), window->number(), number);
        }
    }
    desk.flushLater();
}
}
