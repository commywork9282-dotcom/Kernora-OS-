/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Item {
    id: root

    property bool checked: false
    property bool hovered: false
    property bool pressed: false
    property bool focused: false

    readonly property color accent: M3.classic ? M3.secondary : M3.primary

    implicitWidth: 24
    implicitHeight: 24

    Rectangle {
        anchors.centerIn: parent
        width: 40
        height: 40
        radius: 20
        color: root.checked ? root.accent : M3.surfaceContent
        opacity: root.pressed ? M3.statePressed : root.focused ? M3.stateFocus : root.hovered ? M3.stateHover : 0
        Behavior on opacity {
            enabled: M3.motionScale > 0
            NumberAnimation { duration: M3.durationShort4 }
        }
    }

    Rectangle {
        id: ring

        anchors.centerIn: parent
        width: 20
        height: 20
        radius: 10
        color: "transparent"
        border.width: 2
        border.color: root.checked ? root.accent : root.hovered || root.pressed ? M3.surfaceContent : M3.surfaceVariantContent

        Behavior on border.color {
            enabled: M3.motionScale > 0
            ColorAnimation { duration: M3.durationShort3 }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 10
            height: 10
            radius: 5
            color: root.accent
            scale: root.checked ? 1 : 0
            visible: scale > 0
            Behavior on scale {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationMedium1
                    easing.type: Easing.Bezier
                    easing.bezierCurve: root.checked ? M3.easingEmphasizedDecelerate : M3.easingEmphasizedAccelerate
                }
            }
        }
    }

    Rectangle {
        anchors.centerIn: ring
        width: ring.width + 8
        height: ring.height + 8
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: M3.secondary
        visible: root.focused
    }
}
