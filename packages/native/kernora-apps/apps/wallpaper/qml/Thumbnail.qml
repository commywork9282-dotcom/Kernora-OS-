/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3
import org.kernora.ui

Item {
    id: thumb

    property url image
    property url scene
    property real radius: 20
    property bool applied: false
    property string name

    signal clicked()

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: name
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()

    RoundedClip {
        anchors.fill: parent
        radius: thumb.radius

        Rectangle {
            anchors.fill: parent
            color: M3.surfaceContainerHigh
        }
        Loader {
            anchors.fill: parent
            active: thumb.scene.toString().length > 0
            source: thumb.scene
            onLoaded: {
                item.intro = 1;
                item.phase = 0.3;
            }
        }
        Image {
            anchors.fill: parent
            visible: thumb.scene.toString().length === 0
            source: thumb.image
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        MStateLayer {
            radius: thumb.radius
            color: "white"
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            focused: thumb.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        width: 24
        height: 24
        radius: 12
        visible: thumb.applied
        color: M3.primaryFixed

        MIcon {
            anchors.centerIn: parent
            size: 16
            source: "checkmark"
            color: M3.primaryFixedContent
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: thumb.clicked()
    }
}
