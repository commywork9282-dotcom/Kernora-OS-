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
    property var clock: null
    readonly property var spec: clock ? clock : ({ face: "flex", preset: MClockStyle.defaultPreset, round: true, colour: "default", tone: MClockStyle.defaultTone, large: true, weather: null })
    readonly property bool board: spec.face === "weather" && spec.large !== false
    property color ink: M3.darkScheme.surfaceContent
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

        Rectangle {
            anchors.fill: parent
            color: M3.darkScheme.surface
            opacity: 0.3
        }

        MClock {
            visible: preview.board
            x: 28 * preview.scaleFactor
            y: 28 * preview.scaleFactor
            width: parent.width - 56 * preview.scaleFactor
            height: parent.height - (28 + 48 + 56) * preview.scaleFactor
            face: "weather"
            now: preview.now
            ticking: false
            fontSize: 150 * preview.scaleFactor
            colourId: preview.spec.colour
            tone: preview.spec.tone
            weather: preview.spec.weather || null
            darkBackground: true
        }

        Column {
            id: clockColumn
            visible: !preview.board
            readonly property bool large: preview.spec.large !== false
            readonly property real s: preview.scaleFactor
            x: large ? (parent.width - width) / 2 : 28 * s
            y: large ? Math.max(24 * s, (parent.height - (48 + 56) * s - height) / 2) : 28 * s

            Row {
                x: clockColumn.large ? (clockColumn.width - width) / 2 : 0
                spacing: 12 * clockColumn.s

                MClock {
                    anchors.verticalCenter: parent.verticalCenter
                    now: preview.now
                    ticking: false
                    large: clockColumn.large
                    face: preview.spec.face || "flex"
                    weather: preview.spec.weather || null
                    fontSize: (clockColumn.large ? 150 : 86) * clockColumn.s
                    preset: preview.spec.preset
                    round: preview.spec.round
                    colourId: preview.spec.colour
                    tone: preview.spec.tone
                    darkBackground: true
                }
                MClockDate {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !clockColumn.large
                    stacked: true
                    factor: clockColumn.s
                    now: preview.now
                    weather: preview.spec.weather || null
                    ink: preview.ink
                }
            }
            Item {
                width: 1
                height: 27 * clockColumn.s
                visible: clockColumn.large
            }
            MClockDate {
                x: (clockColumn.width - width) / 2
                visible: clockColumn.large
                factor: clockColumn.s
                now: preview.now
                weather: preview.spec.weather || null
                ink: preview.ink
            }
        }

        Repeater {
            model: [preview.spec.start || "none", preview.spec.end || "none"]

            delegate: Rectangle {
                required property string modelData
                required property int index
                readonly property real s: preview.scaleFactor

                visible: modelData === "dnd" || modelData === "mute"
                x: index === 0 ? 16 * s : parent.width - (16 + 48) * s
                y: parent.height - (32 + 48) * s
                width: 48 * s
                height: width
                radius: width / 2
                color: M3.surfaceContainerHigh

                MIcon {
                    anchors.centerIn: parent
                    size: Math.max(8, Math.round(24 * parent.s))
                    source: parent.modelData === "dnd" ? "do-not-disturb" : "audio-volume-muted"
                    color: M3.surfaceContent
                }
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
