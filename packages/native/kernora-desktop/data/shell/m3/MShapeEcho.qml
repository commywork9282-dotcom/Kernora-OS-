/*
    SPDX-FileCopyrightText: 2023-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes
import "bouncershapes.js" as BouncerShapes

Item {
    id: root

    property int count: 0
    property color color: M3.surfaceContent
    property real cell: 30
    property bool centred: true
    property real bleed: 0

    readonly property bool clear: entries.count === 0
    readonly property bool settled: !rest.running
    readonly property real contentWidth: row.width
    readonly property var order: {
        const list = [0, 1, 2, 3, 4, 5];
        for (let i = list.length - 1; i > 0; --i) {
            const j = Math.floor(Math.random() * (i + 1));
            const keep = list[i];
            list[i] = list[j];
            list[j] = keep;
        }
        return list;
    }
    property int sequence: 0
    property int clearing: 0

    implicitWidth: row.width
    implicitHeight: cell

    function time(ms: real): int {
        return Math.max(1, Math.round(ms * M3.motionScale));
    }

    function live(): int {
        let n = 0;
        for (let i = 0; i < entries.count; ++i) {
            if (entries.get(i).phase === 0) {
                ++n;
            }
        }
        return n;
    }

    function clearAll(): void {
        let index = 0;
        for (let i = 0; i < entries.count; ++i) {
            if (entries.get(i).phase !== 0) {
                continue;
            }
            entries.setProperty(i, "phase", 2);
            const entry = shapes.itemAt(i);
            if (entry) {
                ++root.clearing;
                entry.collapse(index++);
            }
        }
    }

    function collapsed(): void {
        if (--root.clearing > 0) {
            return;
        }
        for (let i = entries.count - 1; i >= 0; --i) {
            if (entries.get(i).phase === 2) {
                entries.remove(i);
            }
        }
        sync();
    }

    function prune(seq: int): void {
        for (let i = 0; i < entries.count; ++i) {
            if (entries.get(i).seq === seq) {
                entries.remove(i);
                return;
            }
        }
    }

    function sync(): void {
        if (root.clearing > 0) {
            return;
        }
        let shown = live();
        if (root.count === 0 && shown > 1) {
            clearAll();
            return;
        }
        if (shown < root.count) {
            rest.restart();
        }
        while (shown < root.count) {
            entries.append({ seq: root.sequence, shape: root.order[root.sequence % root.order.length], phase: 0 });
            ++root.sequence;
            ++shown;
        }
        for (let i = entries.count - 1; i >= 0 && shown > root.count; --i) {
            if (entries.get(i).phase !== 0) {
                continue;
            }
            entries.setProperty(i, "phase", 1);
            const entry = shapes.itemAt(i);
            if (entry) {
                entry.vanish();
            } else {
                entries.remove(i);
            }
            --shown;
        }
    }

    onCountChanged: sync()

    ListModel {
        id: entries
    }

    Timer {
        id: rest
        interval: root.time(350)
    }

    Item {
        x: -root.bleed
        width: root.width + 2 * root.bleed
        height: root.height
        clip: true

        Row {
            id: row
            x: root.bleed + (root.centred ? Math.round((root.width - width) / 2) : Math.min(0, root.width - width))
            height: root.cell

            Repeater {
                id: shapes
                model: entries

                delegate: Item {
                    id: entry

                    required property int seq
                    required property int shape
                    readonly property var art: BouncerShapes.shapes[shape]

                    property real span: 0
                    property real size: root.cell
                    property real grow: 0
                    property real morph: 0

                    width: span
                    height: root.cell

                    function vanish(): void {
                        appear.stop();
                        removal.start();
                    }

                    function collapse(index: int): void {
                        hold.duration = Math.max(0, Math.round(33 * index * M3.motionScale));
                        fold.start();
                    }

                    ParallelAnimation {
                        id: appear
                        running: true
                        NumberAnimation { target: entry; property: "span"; from: 0; to: root.cell; duration: root.time(250); easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 0, 0, 1, 1, 1] }
                        NumberAnimation { target: entry; property: "grow"; from: 0; to: 1; duration: root.time(67); easing.type: Easing.Bezier; easing.bezierCurve: [0.001, 0, 0.5, 1, 1, 1] }
                        SequentialAnimation {
                            PauseAnimation { duration: root.time(33) }
                            NumberAnimation { target: entry; property: "morph"; from: 0; to: 1; duration: root.time(34) }
                            NumberAnimation { target: entry; property: "morph"; from: 1; to: 0; duration: root.time(283); easing.type: Easing.Bezier; easing.bezierCurve: [0.7, 0, 0.6, 1, 1, 1] }
                        }
                    }

                    ParallelAnimation {
                        id: removal
                        NumberAnimation { target: entry; property: "span"; to: 0; duration: root.time(250); easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 0, 0, 1, 1, 1] }
                        NumberAnimation { target: entry; property: "size"; to: 0; duration: root.time(200); easing.type: Easing.Bezier; easing.bezierCurve: [0, 0, 0, 1, 1, 1] }
                        onFinished: root.prune(entry.seq)
                    }

                    SequentialAnimation {
                        id: fold
                        PauseAnimation { id: hold }
                        NumberAnimation { target: entry; property: "size"; to: 0; duration: root.time(450); easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
                        onFinished: root.collapsed()
                    }

                    Shape {
                        x: (entry.span - width) / 2
                        y: (root.cell - height) / 2
                        width: BouncerShapes.viewport
                        height: BouncerShapes.viewport
                        scale: entry.size / BouncerShapes.viewport * entry.grow
                        visible: scale > 0
                        preferredRendererType: Shape.CurveRenderer

                        ShapePath {
                            strokeWidth: -1
                            strokeColor: "transparent"
                            fillColor: root.color
                            PathSvg {
                                path: {
                                    const parts = entry.art.parts;
                                    const from = entry.art.dot;
                                    const to = entry.art.shape;
                                    const t = entry.morph;
                                    let text = "";
                                    for (let i = 0; i < parts.length; ++i) {
                                        text += parts[i];
                                        if (i < from.length) {
                                            text += (from[i] + (to[i] - from[i]) * t).toFixed(3);
                                        }
                                    }
                                    return text;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
