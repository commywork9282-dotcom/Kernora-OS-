/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

Item {
    id: root

    property int level: 4
    property bool error: false
    property color color: "#ffffff"
    property real iconScale: 1
    property real box: 0

    readonly property int drawn: [0, 1, 2, 2, 3][Math.max(0, Math.min(4, level))]
    readonly property real viewportWidth: error ? 18.1 : 16.21
    readonly property real viewportHeight: error ? 13.5 : 12

    readonly property string dotPath: "M8.109,12C8.938,12 9.609,11.328 9.609,10.5C9.609,9.672 8.938,9 8.109,9C7.281,9 6.609,9.672 6.609,10.5C6.609,11.328 7.281,12 8.109,12Z"
    readonly property string innerPath: "M12.659,7.45C13.199,6.91 13.149,6.01 12.479,5.64C11.179,4.92 9.689,4.51 8.109,4.51C6.529,4.51 5.029,4.92 3.739,5.64C3.069,6.01 3.019,6.91 3.559,7.45C3.999,7.89 4.699,7.94 5.259,7.66C6.119,7.24 7.089,7 8.109,7C9.129,7 10.099,7.24 10.959,7.66C11.519,7.94 12.219,7.89 12.659,7.45Z"
    readonly property string outerPath: "M15.85,4.26C16.36,3.75 16.34,2.91 15.76,2.49C13.61,0.93 10.97,0 8.11,0C5.25,0 2.61,0.92 0.46,2.49C-0.12,2.91 -0.14,3.75 0.37,4.26C0.84,4.73 1.59,4.75 2.13,4.37C3.83,3.19 5.89,2.5 8.11,2.5C10.33,2.5 12.39,3.19 14.09,4.37C14.63,4.75 15.38,4.73 15.85,4.26Z"
    readonly property string cutoutPath: "M15.109,13.5C17.871,13.5 20.109,11.261 20.109,8.5C20.109,5.739 17.871,3.5 15.109,3.5C12.348,3.5 10.109,5.739 10.109,8.5C10.109,11.261 12.348,13.5 15.109,13.5Z"
    readonly property string errorPath: "M15.109,5C14.699,5 14.359,5.34 14.359,5.75L14.359,8.75C14.359,9.16 14.699,9.5 15.109,9.5C15.519,9.5 15.859,9.16 15.859,8.75L15.859,5.75C15.859,5.34 15.519,5 15.109,5ZM15.109,12C15.519,12 15.859,11.66 15.859,11.25C15.859,10.84 15.519,10.5 15.109,10.5C14.699,10.5 14.359,10.84 14.359,11.25C14.359,11.66 14.699,12 15.109,12Z"

    implicitHeight: box > 0 ? box : Math.round(12 * iconScale)
    implicitWidth: box > 0 ? box : Math.round(implicitHeight * viewportWidth / viewportHeight)

    onDrawnChanged: canvas.requestPaint()
    onErrorChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        width: root.implicitWidth
        height: root.implicitHeight
        anchors.verticalCenter: parent.verticalCenter
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const s = root.box > 0 ? Math.min(width / root.viewportWidth, height / root.viewportHeight) : height / root.viewportHeight;
            const solid = root.color;
            const dim = Qt.rgba(solid.r, solid.g, solid.b, solid.a * 0.45);
            ctx.save();
            if (root.box > 0) {
                ctx.translate((width - s * root.viewportWidth) / 2, (height - s * root.viewportHeight) / 2);
            }
            ctx.scale(s, s);
            ctx.fillStyle = root.drawn >= 1 ? solid : dim;
            ctx.path = root.dotPath;
            ctx.fill();
            ctx.fillStyle = root.drawn >= 2 ? solid : dim;
            ctx.path = root.innerPath;
            ctx.fill();
            ctx.fillStyle = root.drawn >= 3 ? solid : dim;
            ctx.path = root.outerPath;
            ctx.fill();
            if (root.error) {
                ctx.globalCompositeOperation = "destination-out";
                ctx.fillStyle = "#000000";
                ctx.path = root.cutoutPath;
                ctx.fill();
                ctx.globalCompositeOperation = "source-over";
                ctx.fillStyle = solid;
                ctx.path = root.errorPath;
                ctx.fill();
            }
            ctx.restore();
        }
    }
}
