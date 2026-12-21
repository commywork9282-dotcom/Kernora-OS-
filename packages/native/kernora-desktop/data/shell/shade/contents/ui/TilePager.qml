/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"

Item {
    id: pager

    required property var tiles
    property var entries: []
    property int rows: 4
    property real inset: 16
    property real gap: 8
    property real tileHeight: 72
    property real squish: 1
    property real expansion: 1
    property int page: 0

    property bool covered: false
    readonly property real cell: (width - inset * 2 - gap * 3) / 4
    readonly property int wide: M3.scale >= 1.8 ? 4 : 2
    readonly property real pitch: tileHeight + gap
    readonly property var placed: {
        const result = [];
        let row = 0;
        let column = 0;
        for (const entry of entries) {
            const span = entry.span > 1 ? pager.wide : 1;
            if (column + span > 4) {
                ++row;
                column = 0;
            }
            result.push({ id: entry.id, span: span, row: row, column: column });
            column += span;
        }
        return result;
    }
    readonly property int lines: placed.length > 0 ? placed[placed.length - 1].row + 1 : 0
    readonly property int pages: Math.max(1, Math.ceil(lines / rows))
    readonly property int quickLines: Math.min(2, lines)
    readonly property real quickHeight: Math.max(0, quickLines * pitch - gap)
    readonly property real fullHeight: Math.max(0, Math.min(rows, lines) * pitch - gap)
    readonly property real reveal: Math.max(0, Math.min(1, (expansion - 0.43) / 0.57))
    readonly property real position: -strip.x / Math.max(1, width)
    property bool returning: false

    signal flipped(string id)

    implicitHeight: quickHeight + (fullHeight - quickHeight) * expansion

    onPagesChanged: if (page >= pages) goTo(pages - 1, false)
    onWidthChanged: goTo(page, false)
    onExpansionChanged: {
        if (expansion < 0.43 && page !== 0) {
            goTo(0, false);
            returning = true;
        } else if (expansion <= 0 || expansion >= 1) {
            returning = false;
        }
    }

    function goTo(target: int, animated: bool, speed: var): void {
        const next = Math.max(0, Math.min(pages - 1, target));
        page = next;
        settle.gliding = false;
        settle.stop();
        if (!animated || M3.motionScale <= 0) {
            strip.x = Qt.binding(() => -pager.page * pager.width);
            return;
        }
        settle.response = 2 * Math.PI / Math.sqrt(speed === undefined ? 1500 : 400);
        settle.value = strip.x;
        settle.gliding = true;
        settle.animateTo(-next * width, speed === undefined ? 0 : speed);
    }

    MSpring {
        id: settle
        property bool gliding: false
        dampingRatio: 1
        onValueChanged: if (gliding) strip.x = value
        onSettled: {
            gliding = false;
            strip.x = Qt.binding(() => -pager.page * pager.width);
        }
    }

    DragHandler {
        id: swipe
        property real origin: 0
        enabled: pager.pages > 1 && pager.expansion > 0.99 && !pager.covered
        target: null
        yAxis.enabled: false
        dragThreshold: 8
        grabPermissions: PointerHandler.CanTakeOverFromItems
            | PointerHandler.CanTakeOverFromHandlersOfDifferentType
            | PointerHandler.ApprovesTakeOverByAnything
        onActiveChanged: {
            if (active) {
                settle.gliding = false;
                settle.stop();
                origin = strip.x;
                strip.x = origin;
                return;
            }
            const speed = Math.max(-4000, Math.min(4000, centroid.velocity.x));
            const moved = strip.x - origin;
            const step = Math.abs(speed) > 300 ? (speed < 0 ? 1 : -1)
                : Math.abs(moved) > pager.width / 2 ? (moved < 0 ? 1 : -1) : 0;
            pager.goTo(pager.page + step, true, speed);
        }
        onTranslationChanged: {
            if (active) {
                const low = -(pager.pages - 1) * pager.width;
                const raw = origin + translation.x;
                strip.x = raw > 0 ? raw / 4 : raw < low ? low + (raw - low) / 4 : raw;
            }
        }
    }

    Item {
        id: strip
        width: pager.width * pager.pages
        height: pager.height
        x: -pager.page * pager.width
        opacity: pager.page > 0 ? pager.reveal : pager.returning ? Math.max(0, 1 - pager.expansion / 0.5) : 1

        Repeater {
            id: repeater
            model: pager.placed

            delegate: Item {
                id: slot

                required property int index
                required property var modelData
                readonly property int line: modelData.row % pager.rows
                readonly property int sheet: Math.floor(modelData.row / pager.rows)
                readonly property bool quick: modelData.row < 2

                readonly property real bounce: bounceSpring.value
                readonly property Item before: index > 0 ? neighbour(-1) : null
                readonly property Item after: neighbour(1)
                readonly property real growBefore: before ? bounce - before.bounce : 0
                readonly property real growAfter: after ? bounce - after.bounce : 0
                readonly property bool pushing: tile.item !== null && tile.item.bounceOnPress && tile.item.pressing

                function neighbour(step: int): Item {
                    repeater.count;
                    const other = pager.placed[index + step];
                    return other && other.row === modelData.row ? repeater.itemAt(index + step) : null;
                }

                x: sheet * pager.width + pager.inset + modelData.column * (pager.cell + pager.gap)
                y: line * (pager.tileHeight * pager.squish + pager.gap)
                width: modelData.span * pager.cell + (modelData.span - 1) * pager.gap
                height: pager.tileHeight * pager.squish
                opacity: quick ? 1 : pager.reveal
                visible: opacity > 0 && x + strip.x < pager.width && x + width + strip.x > 0

                onPushingChanged: {
                    if (pushing) {
                        release.stop();
                        bounceSpring.animateTo(8);
                    } else {
                        release.waited = 0;
                        release.start();
                    }
                }

                MSpring {
                    id: bounceSpring
                    dampingRatio: 1
                    response: 2 * Math.PI / Math.sqrt(1500)
                }
                Timer {
                    id: release
                    property int waited: 0
                    interval: 16
                    repeat: true
                    onTriggered: {
                        waited += interval;
                        if (bounceSpring.value >= 6 || waited >= 1000) {
                            stop();
                            bounceSpring.animateTo(0);
                        }
                    }
                }

                Loader {
                    id: tile
                    x: -slot.growBefore
                    width: slot.width + slot.growBefore + slot.growAfter
                    height: slot.height
                    sourceComponent: pager.tiles[slot.modelData.id]
                    onLoaded: {
                        item.compact = Qt.binding(() => slot.modelData.span === 1);
                        item.squish = Qt.binding(() => pager.squish);
                        item.flipped.connect(() => pager.flipped(slot.modelData.id));
                    }
                }
            }
        }
    }
}
