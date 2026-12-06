// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects

Item {
    id: marquee

    property string text
    property font font
    property color color
    property bool active: true

    readonly property real lineWidth: Math.ceil(label.implicitWidth)
    readonly property bool overflows: lineWidth > width + 0.5
    readonly property real gap: width / 3
    readonly property real ghostStart: lineWidth - width + gap
    readonly property real maxScroll: ghostStart + width
    readonly property real ghostOffset: lineWidth + gap
    readonly property real fadeStop: lineWidth + width / 6
    readonly property real maxFadeScroll: ghostStart + lineWidth + lineWidth
    readonly property real fadeLength: 12
    property real scroll: 0
    property bool scrolling: false
    readonly property real leftFade: scrolling && scroll <= fadeStop ? strength(scroll) : 0
    readonly property real rightFade: !overflows ? 0 : scrolling ? strength(maxFadeScroll - scroll) : strength(lineWidth - width)
    readonly property real leftEdge: leftFade * fadeLength / Math.max(1, width)
    readonly property real rightEdge: rightFade * fadeLength / Math.max(1, width)

    function strength(distance) {
        return Math.max(0, Math.min(1, distance / fadeLength));
    }

    function ramp(t) {
        return 0.5 - Math.sin(Math.asin(1 - 2 * t) / 3);
    }

    implicitHeight: 20

    Item {
        id: content
        anchors.fill: parent
        clip: true
        visible: !marquee.overflows
        layer.enabled: marquee.overflows

        Text {
            id: label
            x: -marquee.scroll
            height: parent.height
            text: marquee.text
            font: marquee.font
            color: marquee.color
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
        }
        Text {
            x: -marquee.scroll + marquee.ghostOffset
            height: parent.height
            visible: marquee.scrolling && marquee.scroll > marquee.ghostStart
            text: marquee.text
            font: marquee.font
            color: marquee.color
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
        }
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: marquee.overflows
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, marquee.leftEdge > 0 ? 0 : 1) }
            GradientStop { position: marquee.leftEdge * 0.25; color: Qt.rgba(1, 1, 1, marquee.leftEdge > 0 ? marquee.ramp(0.25) : 1) }
            GradientStop { position: marquee.leftEdge * 0.5; color: Qt.rgba(1, 1, 1, marquee.leftEdge > 0 ? 0.5 : 1) }
            GradientStop { position: marquee.leftEdge * 0.75; color: Qt.rgba(1, 1, 1, marquee.leftEdge > 0 ? marquee.ramp(0.75) : 1) }
            GradientStop { position: marquee.leftEdge; color: "white" }
            GradientStop { position: 1 - marquee.rightEdge; color: "white" }
            GradientStop { position: 1 - marquee.rightEdge * 0.75; color: Qt.rgba(1, 1, 1, marquee.rightEdge > 0 ? marquee.ramp(0.75) : 1) }
            GradientStop { position: 1 - marquee.rightEdge * 0.5; color: Qt.rgba(1, 1, 1, marquee.rightEdge > 0 ? 0.5 : 1) }
            GradientStop { position: 1 - marquee.rightEdge * 0.25; color: Qt.rgba(1, 1, 1, marquee.rightEdge > 0 ? marquee.ramp(0.25) : 1) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, marquee.rightEdge > 0 ? 0 : 1) }
        }
    }

    MultiEffect {
        anchors.fill: parent
        visible: marquee.overflows
        source: content
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
        autoPaddingEnabled: false
    }

    SequentialAnimation {
        running: marquee.overflows && marquee.active
        PauseAnimation { duration: 1200 }
        PropertyAction { target: marquee; property: "scrolling"; value: true }
        SequentialAnimation {
            loops: 3
            PropertyAction { target: marquee; property: "scroll"; value: 0 }
            NumberAnimation {
                target: marquee
                property: "scroll"
                from: 0
                to: marquee.maxScroll
                duration: Math.max(1, marquee.maxScroll / 30 * 1000)
            }
            PauseAnimation { duration: 1200 }
        }
        PropertyAction { target: marquee; property: "scrolling"; value: false }
        PropertyAction { target: marquee; property: "scroll"; value: 0 }
    }
}
