/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: button

    property string text
    property bool filled: false
    property string role: "plainLabelLarge"
    property bool compose: false

    signal clicked()

    readonly property color content: filled ? M3.primaryContent : M3.surfaceContent
    readonly property real textBox: role.startsWith("plain") ? Math.ceil(label.font.pixelSize * 1.444) : label.implicitHeight

    implicitWidth: Math.max(48, label.implicitWidth + 32)
    implicitHeight: Math.max(48, textBox + 28)
    opacity: enabled ? 1 : 0.3
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    Rectangle {
        id: shape
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: button.textBox + 16
        radius: height / 2
        color: button.filled ? M3.primary : "transparent"
        border.width: button.filled ? 0 : 1
        border.color: M3.primary

        MText {
            id: label
            anchors.centerIn: parent
            role: button.role
            text: button.text
            color: button.content
        }
        DialogFocusRing {
            shown: button.activeFocus && !button.compose
            corner: shape.radius
        }
        MStateLayer {
            radius: shape.radius
            color: button.compose ? button.content : MShade.ripple
            pressedOpacity: button.compose ? 0.09 : 0.167
            hoverOpacity: button.compose ? M3.stateHover : 0.04
            focusOpacity: button.compose ? M3.stateFocus : 0.12
            stateDuration: button.compose ? M3.durationShort4 : 80
            stateLinear: !button.compose
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            focused: button.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }
}
