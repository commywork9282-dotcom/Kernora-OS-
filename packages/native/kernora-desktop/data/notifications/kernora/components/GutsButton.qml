/*
    SPDX-FileCopyrightText: 2019-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

Item {
    id: button

    property string text
    property bool filled: false

    signal clicked

    implicitWidth: Math.max(48, buttonLabel.implicitWidth + 32)
    implicitHeight: 48
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()

    Rectangle {
        id: pill
        y: 6
        width: parent.width
        height: parent.height - 12
        radius: height / 2
        color: button.filled ? M3.primary : "transparent"
        border.width: button.filled ? 0 : 1
        border.color: M3.primary

        MStateLayer {
            radius: pill.radius
            color: button.filled ? M3.primaryContent : M3.surfaceContent
            hovered: buttonMouse.containsMouse
            pressed: buttonMouse.pressed
            focused: button.activeFocus
            pressPoint: Qt.point(buttonMouse.mouseX, buttonMouse.mouseY - 6)
        }

        MText {
            id: buttonLabel
            anchors.centerIn: parent
            role: "labelLarge"
            color: button.filled ? M3.primaryContent : M3.surfaceContent
            text: button.text
        }
    }

    MouseArea {
        id: buttonMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: button.clicked()
    }
}
