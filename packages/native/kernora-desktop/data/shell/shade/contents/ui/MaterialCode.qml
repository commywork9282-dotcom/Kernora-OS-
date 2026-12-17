/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import "m3"
import "QrMatrix.js" as QrMatrix
import "QrPieces.js" as QrPieces

Item {
    id: code

    property string content
    property bool plain: false
    property real margin: 23
    property real elapsed: 0

    readonly property var matrix: QrMatrix.encode(content)
    readonly property real module: matrix.size > 0 ? (width - 2 * margin) / matrix.size : 0
    readonly property bool still: M3.motionScale <= 0
    readonly property real now: still ? 1e6 : elapsed
    readonly property var pieces: QrPieces.build(matrix)
    readonly property var centres: QrPieces.centres()
    readonly property var tones: ({
        primary: M3.lightScheme.primary,
        secondary: M3.lightScheme.secondary,
        tertiary: M3.lightScheme.tertiary,
        tertiaryContainer: M3.lightScheme.tertiaryContainer,
        ink: M3.lightScheme.surfaceContent
    })

    implicitWidth: 264
    implicitHeight: 264
    activeFocusOnTab: true
    Accessible.role: Accessible.Graphic
    Accessible.name: i18n("QR code")
    Accessible.description: plain ? "" : i18n("Pause the animation")
    Accessible.onPressAction: plain = true
    Keys.onSpacePressed: plain = true
    Keys.onReturnPressed: plain = true

    onContentChanged: {
        plain = false;
        elapsed = 0;
        clock.restart();
    }
    onNowChanged: if (modules.shown < QrPieces.settled) modules.requestPaint()
    onPiecesChanged: {
        modules.shown = 0;
        modules.requestPaint();
    }
    onModuleChanged: modules.requestPaint()
    onTonesChanged: modules.requestPaint()

    FrameAnimation {
        id: clock
        running: code.visible && !code.plain && !code.still && code.content.length > 0
        onTriggered: code.elapsed += Math.min(100, frameTime * 1000) / M3.motionScale
    }

    Item {
        anchors.fill: parent
        visible: !code.plain && code.now >= 250
        scale: 0.8 + 0.2 * QrPieces.emphasized((code.now - 250) / 833)

        MShape {
            anchors.fill: parent
            shape: "cookie4"
            color: M3.lightScheme.surfaceContainerHighest
            opacity: Math.max(0, Math.min(1, (code.now - 250) / 333))
        }
        Repeater {
            model: QrPieces.dots(code.width / 2, code.width / 2 - code.margin)

            delegate: Rectangle {
                id: dot
                required property var modelData
                readonly property real angle: code.now / 3000 * 2 * Math.PI
                x: code.width / 2 + modelData.x - width / 2 + modelData.reach * Math.sin(angle + modelData.phase) + modelData.sway * Math.sin(2 * angle + modelData.turn)
                y: code.height / 2 + modelData.y - height / 2 + modelData.reach * Math.cos(angle + modelData.turn) + modelData.sway * Math.sin(2 * angle + modelData.phase)
                width: 5
                height: 5
                radius: modelData.round ? 2.5 : 1.5
                color: code.tones[modelData.tone]
                opacity: modelData.alpha
            }
        }
    }

    Canvas {
        id: modules
        property real shown: 0
        anchors.fill: parent
        anchors.margins: code.margin
        visible: !code.plain
        onPaint: {
            const context = getContext("2d");
            context.reset();
            QrPieces.paint(context, code.pieces, code.module, code.tones, code.now);
            shown = code.now;
        }
    }

    Repeater {
        model: code.matrix.size > 0 && !code.plain ? [[0, 0], [code.matrix.size - 7, 0], [0, code.matrix.size - 7]] : []

        delegate: Item {
            id: finder
            required property var modelData
            required property int index
            readonly property real spin: code.now - 1167
            readonly property real grown: QrPieces.emphasized(spin / 1667)
            x: code.margin + modelData[0] * code.module
            y: code.margin + modelData[1] * code.module
            width: 7 * code.module
            height: width

            Rectangle {
                anchors.centerIn: parent
                width: 115 / 17 * code.module
                height: width
                radius: width / 2
                color: "transparent"
                border.width: 15 / 17 * code.module
                border.color: code.tones.primary
                antialiasing: true
                scale: QrPieces.emphasized((code.now - 833) / 834)
                visible: scale > 0
            }
            Shape {
                readonly property real unit: 3 * code.module / 51
                x: parent.width / 2
                y: parent.height / 2
                width: 0
                height: 0
                scale: unit * finder.grown
                visible: finder.spin > 0
                rotation: code.still ? 0 : (finder.spin <= 1667 ? finder.grown * 180 : 0) + (finder.spin - 1667) * 360 / 4410
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeWidth: -1
                    strokeColor: "transparent"
                    fillColor: code.tones.primary
                    PathSvg { path: QrPieces.outline(code.centres[finder.index]) }
                }
            }
        }
    }

    PlainCode {
        anchors.fill: parent
        visible: code.plain
        matrix: code.matrix
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -4
        radius: 32
        color: "transparent"
        border.width: 3
        border.color: M3.secondary
        visible: code.activeFocus
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: code.plain ? Qt.ArrowCursor : Qt.PointingHandCursor
        onClicked: code.plain = true
    }
}
