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

    signal clicked()

    readonly property color content: filled ? M3.primaryContent : M3.surfaceContent

    implicitWidth: Math.max(48, label.implicitWidth + 32)
    implicitHeight: 48
    opacity: enabled ? 1 : 0.38
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    Rectangle {
        id: shape
        y: 6
        width: parent.width
        height: 36
        radius: 18
        color: button.filled ? M3.primary : "transparent"
        border.width: button.filled ? 0 : 1
        border.color: M3.outlineVariant

        MText {
            id: label
            anchors.centerIn: parent
            role: "labelLarge"
            text: button.text
            color: button.content
        }
        MStateLayer {
            radius: shape.radius
            color: button.content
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
