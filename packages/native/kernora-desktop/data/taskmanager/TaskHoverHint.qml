/*
    SPDX-FileCopyrightText: 2026 Kernora Developers

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

import org.kde.plasma.core as PlasmaCore
import org.kernora.m3

PlasmaCore.Dialog {
    id: hint

    required property string text
    required property rect target
    required property rect area
    required property int edge

    readonly property real dp: M3.scale
    readonly property real pad: Math.ceil(8 * dp)
    readonly property real arrowSize: 10 * dp
    readonly property real arrowRadius: 2 * dp
    readonly property real gap: 4 * dp
    readonly property real margin: 4 * dp
    readonly property bool vertical: edge === PlasmaCore.Types.LeftEdge || edge === PlasmaCore.Types.RightEdge
    readonly property bool pointsUp: edge === PlasmaCore.Types.TopEdge
    readonly property real cardHeight: body.height + (vertical ? 0 : arrowSize - arrowRadius)
    readonly property real tipX: target.x + target.width / 2
    readonly property real cardX: {
        if (vertical) {
            return edge === PlasmaCore.Types.LeftEdge ? target.x + target.width + gap : target.x - gap - body.width;
        }
        const left = area.x + margin;
        const right = area.x + area.width - margin;
        if (tipX - body.width / 2 < left) {
            return left;
        }
        if (tipX + body.width / 2 > right) {
            return right - body.width;
        }
        return tipX - body.width / 2;
    }
    readonly property real cardY: {
        if (vertical) {
            return target.y + (target.height - body.height) / 2;
        }
        return pointsUp ? target.y + target.height + gap : target.y - gap - cardHeight;
    }

    location: PlasmaCore.Types.Floating
    type: PlasmaCore.Dialog.CriticalNotification
    backgroundHints: PlasmaCore.Dialog.NoBackground
    flags: Qt.WindowDoesNotAcceptFocus
    outputOnly: true
    visible: true

    x: Math.round(cardX - pad)
    y: Math.round(cardY - pad)

    mainItem: Item {
        id: frame

        width: Math.ceil(body.width + 2 * hint.pad)
        height: Math.ceil(hint.cardHeight + 2 * hint.pad)
        opacity: 0

        Component.onCompleted: reveal.start()

        NumberAnimation {
            id: reveal
            target: frame
            property: "opacity"
            from: 0
            to: 1
            duration: 15
        }

        Item {
            id: card

            x: hint.cardX - Math.round(hint.cardX - hint.pad)
            y: hint.cardY - Math.round(hint.cardY - hint.pad)
            width: body.width
            height: hint.cardHeight
            visible: false

            Rectangle {
                id: body

                y: hint.pointsUp ? hint.arrowSize - hint.arrowRadius : 0
                width: label.width + 32 * hint.dp
                height: label.height + 16 * hint.dp
                radius: Math.min(28 * hint.dp, height / 2)
                color: M3.surfaceContainer

                Text {
                    id: label

                    x: 16 * hint.dp
                    y: 8 * hint.dp
                    width: Math.min(implicitWidth, 308 * hint.dp)
                    text: hint.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    lineHeightMode: Text.FixedHeight
                    lineHeight: Math.round(20 * hint.dp)
                    verticalAlignment: Text.AlignVCenter
                    color: M3.surfaceContent
                    font: Qt.font({ family: M3.typeface, pixelSize: Math.round(14 * hint.dp), weight: 400, variableAxes: { "opsz": 14, "ROND": 2 } })
                }
            }

            Shape {
                id: arrow

                readonly property real side: Math.hypot(hint.arrowSize / 2, hint.arrowSize)
                readonly property real pullX: hint.arrowRadius * (hint.arrowSize / 2) / side
                readonly property real pullY: hint.arrowRadius * hint.arrowSize / side
                readonly property real base: hint.pointsUp ? hint.arrowSize : 0
                readonly property real tip: hint.pointsUp ? 0 : hint.arrowSize
                readonly property real bend: hint.pointsUp ? pullY : hint.arrowSize - pullY

                visible: !hint.vertical
                x: hint.tipX - hint.cardX - hint.arrowSize / 2
                y: hint.pointsUp ? 0 : body.height - hint.arrowRadius
                width: hint.arrowSize
                height: hint.arrowSize
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeWidth: -1
                    strokeColor: "transparent"
                    fillColor: M3.surfaceContainer
                    startX: 0
                    startY: arrow.base

                    PathLine { x: hint.arrowSize / 2 - arrow.pullX; y: arrow.bend }
                    PathQuad { x: hint.arrowSize / 2 + arrow.pullX; y: arrow.bend; controlX: hint.arrowSize / 2; controlY: arrow.tip }
                    PathLine { x: hint.arrowSize; y: arrow.base }
                    PathLine { x: 0; y: arrow.base }
                }
            }
        }

        MultiEffect {
            anchors.fill: card
            source: card
            shadowEnabled: true
            shadowColor: "#000000"
            shadowOpacity: M3.dark ? 0.3 : 0.15
            shadowBlur: 1
            blurMax: Math.round(6 * hint.dp)
            shadowHorizontalOffset: 0
            shadowVerticalOffset: hint.dp
        }
    }
}
