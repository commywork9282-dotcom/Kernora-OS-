/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property bool checked: false
    property bool indeterminate: false
    property bool hovered: false
    property bool pressed: false
    property bool focused: false
    property bool error: false

    readonly property bool filled: checked || indeterminate
    readonly property color accent: error ? M3.error : M3.classic ? M3.secondary : M3.primary
    readonly property color mark: error ? M3.errorContent : M3.classic ? M3.secondaryContent : M3.primaryContent

    implicitWidth: 24
    implicitHeight: 24

    Rectangle {
        anchors.centerIn: parent
        width: 40
        height: 40
        radius: 20
        color: root.filled ? root.accent : M3.surfaceContent
        opacity: root.pressed ? M3.statePressed : root.focused ? M3.stateFocus : root.hovered ? M3.stateHover : 0
        Behavior on opacity {
            enabled: M3.motionScale > 0
            NumberAnimation { duration: M3.durationShort4 }
        }
    }

    Rectangle {
        id: box

        anchors.centerIn: parent
        width: 18
        height: 18
        radius: 2
        color: root.filled ? root.accent : "transparent"
        border.width: root.filled ? 0 : 2
        border.color: root.error ? M3.error : root.hovered || root.pressed ? M3.surfaceContent : M3.surfaceVariantContent

        Behavior on color {
            enabled: M3.motionScale > 0
            ColorAnimation {
                duration: M3.durationShort3
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }

        Item {
            id: reveal

            property real progress: root.checked && !root.indeterminate ? 1 : 0

            width: Math.round(box.width * progress)
            height: box.height
            clip: true
            visible: progress > 0

            Behavior on progress {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationShort4
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }

            Shape {
                width: box.width
                height: box.height
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeColor: root.mark
                    strokeWidth: 2
                    fillColor: "transparent"
                    capStyle: ShapePath.SquareCap
                    joinStyle: ShapePath.MiterJoin
                    startX: 4.2
                    startY: 9.2
                    PathLine { x: 7.4; y: 12.4 }
                    PathLine { x: 13.8; y: 6.0 }
                }
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 10
            height: 2
            color: root.mark
            scale: root.indeterminate ? 1 : 0
            visible: scale > 0
            Behavior on scale {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationShort4
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }
        }
    }

    Rectangle {
        anchors.centerIn: box
        width: box.width + 8
        height: box.height + 8
        radius: 6
        color: "transparent"
        border.width: 2
        border.color: M3.secondary
        visible: root.focused
    }
}
