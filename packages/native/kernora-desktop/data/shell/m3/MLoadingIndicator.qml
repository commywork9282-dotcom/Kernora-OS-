/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "loadingshapes.js" as LoadingShapes

Item {
    id: root

    property bool running: true
    property bool contained: false
    property color color: contained ? M3.primaryContainerContent : M3.primary
    property color containerColor: M3.primaryContainer

    readonly property bool animating: running && visible && !M3.classic && M3.motionScale > 0

    implicitWidth: 48
    implicitHeight: 48

    property real clock: 0

    NumberAnimation on clock {
        running: root.animating
        from: 0
        to: 81900
        duration: 81900
        loops: Animation.Infinite
    }

    function spring(ms: real): real {
        const s = ms / 1000;
        return 1 - Math.exp(-8.48528 * s) * (Math.cos(11.31371 * s) + 0.75 * Math.sin(11.31371 * s));
    }

    onClockChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onContainerColorChanged: canvas.requestPaint()
    onContainedChanged: canvas.requestPaint()

    MCircularProgress {
        anchors.fill: parent
        visible: M3.classic
        running: root.running && M3.classic
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        visible: !M3.classic
        renderStrategy: Canvas.Cooperative

        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const size = Math.min(width, height);
            const cx = width / 2;
            const cy = height / 2;
            if (root.contained) {
                ctx.fillStyle = root.containerColor;
                ctx.beginPath();
                ctx.arc(cx, cy, size / 2, 0, 2 * Math.PI);
                ctx.fill();
            }
            const count = LoadingShapes.shapes.length;
            const step = Math.floor(root.clock / 650);
            const t = root.clock - step * 650;
            const progress = root.spring(t);
            const shape = step + Math.floor(progress);
            const from = LoadingShapes.shapes[shape % count];
            const to = LoadingShapes.shapes[(shape + 1) % count];
            const n = LoadingShapes.samples;
            const scale = size * (root.contained ? 0.66 : 0.79);
            const f = progress - Math.floor(progress);
            const turn = (140 * step + 50 * t / 650 + 90 * progress - 90) * Math.PI / 180;
            ctx.fillStyle = root.color;
            ctx.beginPath();
            for (let k = 0; k < n; ++k) {
                const r = (from[k] + (to[k] - from[k]) * f) * scale;
                const a = 2 * Math.PI * k / n + turn;
                const x = cx + r * Math.cos(a);
                const y = cy + r * Math.sin(a);
                if (k === 0) {
                    ctx.moveTo(x, y);
                } else {
                    ctx.lineTo(x, y);
                }
            }
            ctx.closePath();
            ctx.fill();
        }
    }
}
