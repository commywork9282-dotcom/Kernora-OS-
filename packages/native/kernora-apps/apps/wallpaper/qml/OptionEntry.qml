/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3

Item {
    id: entry

    property string title
    property string description
    property bool first: false
    property bool last: false
    property bool large: false
    default property alias icon: iconBox.data
    property bool hasIcon: true

    signal clicked()

    readonly property real padding: large ? 16 : 12

    implicitHeight: Math.max(hasIcon ? 60 : 0, texts.implicitHeight) + padding * 2
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: description
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()

    Rectangle {
        id: background
        anchors.fill: parent
        color: M3.surfaceBright
        topLeftRadius: entry.first ? 28 : 4
        topRightRadius: entry.first ? 28 : 4
        bottomLeftRadius: entry.last ? 28 : 4
        bottomRightRadius: entry.last ? 28 : 4
    }

    MStateLayer {
        topLeftRadius: background.topLeftRadius
        topRightRadius: background.topRightRadius
        bottomLeftRadius: background.bottomLeftRadius
        bottomRightRadius: background.bottomRightRadius
        color: M3.surfaceContent
        hovered: mouse.containsMouse
        pressed: mouse.pressed
        focused: entry.activeFocus
        pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
    }

    Column {
        id: texts
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.right: entry.hasIcon ? iconBox.left : parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter

        MText {
            width: parent.width
            role: "titleLarge"
            font.pixelSize: 20
            color: M3.surfaceContent
            wrapMode: Text.Wrap
            text: entry.title
        }
        MText {
            width: parent.width
            visible: text.length > 0
            role: "bodyMedium"
            color: M3.surfaceVariantContent
            wrapMode: Text.Wrap
            text: entry.description
        }
    }

    Rectangle {
        id: iconBox
        visible: entry.hasIcon
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 60
        height: 60
        radius: 18
        color: M3.surfaceContainer
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: entry.clicked()
    }
}
