/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kernora.m3
import org.kernora.ui

Item {
    id: preview

    property url image
    property url scene
    property real phase: 0.35
    property color ink: "white"
    property real radius: 16
    property date now: new Date()
    readonly property real scaleFactor: width / Math.max(1, Screen.width)

    Timer {
        interval: 1000
        running: preview.visible
        repeat: true
        onTriggered: preview.now = new Date()
    }

    RoundedClip {
        anchors.fill: parent
        radius: preview.radius

        Rectangle {
            anchors.fill: parent
            color: M3.surfaceContainerHigh
        }
        Loader {
            id: sceneLoader
            anchors.fill: parent
            active: preview.scene.toString().length > 0
            source: preview.scene
            onLoaded: item.intro = 1
        }
        Binding {
            target: sceneLoader.item
            property: "phase"
            value: preview.phase
            when: sceneLoader.status === Loader.Ready
        }
        Image {
            anchors.fill: parent
            visible: preview.scene.toString().length === 0
            source: preview.image
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.3

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: preview.now.toLocaleTimeString(Qt.locale(), Qt.locale().name === "C" ? "HH:mm" : Locale.ShortFormat)
                color: preview.ink
                font.family: M3.typeface
                font.weight: Font.Light
                font.pixelSize: Math.max(1, Math.round(136 * preview.scaleFactor))
                font.variableAxes: { "ROND": 100, "opsz": 136 }
                renderType: Text.QtRendering
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: preview.now.toLocaleDateString(Qt.locale(), "dddd, d MMMM")
                color: preview.ink
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(22 * preview.scaleFactor))
                renderType: Text.QtRendering
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Math.round(48 * preview.scaleFactor)
            text: i18nd("kernora-ui", "Swipe up or start typing")
            color: preview.ink
            font.family: M3.typeface
            font.pixelSize: Math.max(1, Math.round(15 * preview.scaleFactor))
            font.weight: Font.Medium
            renderType: Text.QtRendering
        }
    }
}
