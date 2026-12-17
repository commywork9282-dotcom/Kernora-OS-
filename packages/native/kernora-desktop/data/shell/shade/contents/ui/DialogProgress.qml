/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import "m3"

Item {
    id: root

    property bool running: false
    property color rest: M3.surfaceContainerHigh
    property real corner: 0

    property real travel: 0

    implicitWidth: 152
    implicitHeight: 4

    Rectangle {
        anchors.fill: parent
        visible: !root.running
        radius: root.corner
        color: root.rest
    }

    Item {
        anchors.fill: parent
        visible: root.running
        clip: true

        Rectangle {
            anchors.fill: parent
            color: M3.surfaceContainerHigh
        }
        Rectangle {
            width: root.width * 144 / 340
            height: parent.height
            x: root.width * (180 - 197.6 + 620.2 * root.travel) / 340 - width / 2
            color: M3.primary
        }
    }

    NumberAnimation {
        target: root
        property: "travel"
        running: root.running && root.visible && M3.motionScale > 0
        from: 0
        to: 1
        duration: 2000
        loops: Animation.Infinite
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.0375, 0, 0.1288, 0.0895, 0.25, 0.2186, 0.3224, 0.2956, 0.4367, 0.4176, 0.4833, 0.4898, 0.69, 0.8097, 0.7933, 0.95, 1, 1]
    }
}
