/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Item {
    id: clock

    property date now: new Date()
    property bool ticking: true
    property bool large: true
    property real fontSize: large ? 150 : 86
    property int preset: 3
    property bool round: true
    property string colourId: "default"
    property int tone: 75
    property bool darkBackground: true
    property color colour: MClockStyle.colour(colourId, tone, darkBackground)
    property bool use24: Qt.locale().timeFormat(Locale.ShortFormat).indexOf("H") >= 0

    readonly property var axes: MClockStyle.presets[Math.max(0, Math.min(MClockStyle.presets.length - 1, preset))]
    readonly property font face: probe.font
    readonly property string hours: Qt.formatTime(now, use24 ? "HH" : "hh")
    readonly property string minutes: Qt.formatTime(now, "mm")
    readonly property real cellWidth: Math.max(1, metrics.advanceWidth)
    readonly property real cellHeight: fontSize * 147.25 / 150
    readonly property real buffer: 8 * fontSize / 150

    implicitWidth: large ? cellWidth * 2 : line.implicitWidth
    implicitHeight: large ? cellHeight * 2 + buffer : line.implicitHeight

    Timer {
        interval: 1000
        running: clock.ticking && clock.visible
        repeat: true
        onTriggered: clock.now = new Date()
    }

    Text {
        id: probe
        visible: false
        text: "0"
        font.family: M3.typeface
        font.pixelSize: Math.max(1, Math.round(clock.fontSize))
        font.variableAxes: { "wght": clock.axes.weight, "wdth": clock.axes.width, "ROND": clock.round ? 100 : 0, "slnt": 0, "opsz": 144 }
        font.features: { "tnum": 1 }
    }

    TextMetrics {
        id: metrics
        font: clock.face
        text: "0"
    }

    component Digit: Text {
        required property int column
        required property int row
        required property string digit

        x: column * clock.cellWidth + (clock.cellWidth - implicitWidth) / 2
        y: row * (clock.cellHeight + clock.buffer) + (clock.cellHeight - implicitHeight) / 2
        text: digit
        color: clock.colour
        font: clock.face
        renderType: Text.QtRendering
    }

    Item {
        anchors.fill: parent
        visible: clock.large

        Digit { column: 0; row: 0; digit: clock.hours.charAt(0) }
        Digit { column: 1; row: 0; digit: clock.hours.charAt(1) }
        Digit { column: 0; row: 1; digit: clock.minutes.charAt(0) }
        Digit { column: 1; row: 1; digit: clock.minutes.charAt(1) }
    }

    Text {
        id: line
        visible: !clock.large
        text: Qt.formatTime(clock.now, clock.use24 ? "HH:mm" : "h:mm")
        color: clock.colour
        font: clock.face
        renderType: Text.QtRendering
    }
}
