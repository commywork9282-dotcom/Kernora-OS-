/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: ring

    property bool shown: false
    property real corner: height / 2
    property real grow: 1

    anchors.fill: parent
    visible: shown

    onShownChanged: {
        growth.stop();
        if (shown && M3.motionScale > 0) {
            grow = 0;
            growth.start();
        } else {
            grow = 1;
        }
    }

    NumberAnimation {
        id: growth
        target: ring
        property: "grow"
        from: 0
        to: 1
        duration: Math.round(300 * M3.motionScale)
        easing.type: Easing.OutBack
        easing.overshoot: 4
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: Math.max(0, ring.corner - 1 + 1.5 * ring.grow)
        color: "transparent"
        border.width: 3 * ring.grow
        border.color: M3.secondaryContent
        antialiasing: true
    }

    Rectangle {
        anchors.fill: parent
        radius: Math.max(0, ring.corner - 1 + ring.grow)
        color: "transparent"
        border.width: 2 * ring.grow
        border.color: M3.secondary
        antialiasing: true
    }
}
