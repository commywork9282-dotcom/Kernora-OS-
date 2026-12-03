/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3

Item {
    id: button

    property string text
    property bool filled: true

    signal clicked()

    implicitWidth: label.implicitWidth + 48
    implicitHeight: 56
    activeFocusOnTab: enabled
    Accessible.role: Accessible.Button
    Accessible.name: text
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: !button.filled ? "transparent" : button.enabled ? M3.primary : M3.withAlpha(M3.surfaceContent, 0.12)
        border.width: button.filled ? 0 : 1
        border.color: M3.outlineVariant

        MText {
            id: label
            anchors.centerIn: parent
            role: "labelLarge"
            color: !button.enabled ? M3.withAlpha(M3.surfaceContent, 0.38) : button.filled ? M3.primaryContent : M3.primary
            text: button.text
        }
        MStateLayer {
            radius: parent.radius
            color: button.filled ? M3.primaryContent : M3.primary
            hovered: mouse.containsMouse && button.enabled
            pressed: mouse.pressed
            focused: button.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: button.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: button.clicked()
    }
}
