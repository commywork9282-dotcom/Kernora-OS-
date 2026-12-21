/*
    SPDX-FileCopyrightText: 2015 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

Item {
    id: root

    property bool error: false
    property color color: "#ffffff"
    property real iconScale: 1

    readonly property real viewportWidth: error ? 51.36 : 44.72
    readonly property real viewportHeight: error ? 33.04 : 26.08

    readonly property string cablePath: "M13.9 2.56l-3.08-2.55L0 13.04l10.82 13.04 3.08-2.55L5.2 13.04l8.7-10.48zM12.36 15.04h4v-4h-4v4zm20-4h-4v4h4v-4zm-12 4h4v-4h-4v4zm13.54-15.04l-3.08 2.55L39.52 13.04l-8.7 10.48 3.08 2.55L44.72 13.04 33.9 0z"
    readonly property string errorPath: "M47.36 29.04h4v4h-4zM47.36 9.04h4v16.1h-4z"

    implicitHeight: 13 * iconScale
    implicitWidth: implicitHeight * viewportWidth / viewportHeight

    onErrorChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        width: Math.ceil(root.implicitWidth)
        height: Math.ceil(root.implicitHeight)
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const s = root.implicitHeight / root.viewportHeight;
            ctx.scale(s, s);
            ctx.fillStyle = root.color;
            ctx.path = root.cablePath;
            ctx.fill();
            if (root.error) {
                ctx.path = root.errorPath;
                ctx.fill();
            }
        }
    }
}
