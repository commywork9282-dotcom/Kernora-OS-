/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui

QQC2.AbstractButton {
    id: option

    property var colours: ["#808080", "#808080", "#808080", "#808080"]
    property bool selected: false
    property string name
    property real progress: selected ? 1 : 0
    readonly property real stroke: 3

    implicitWidth: 54
    implicitHeight: 54
    Accessible.name: name
    QQC2.ToolTip.visible: hovered && name.length > 0
    QQC2.ToolTip.text: name
    QQC2.ToolTip.delay: 400

    Behavior on progress {
        NumberAnimation { duration: 333; easing.type: Easing.InOutSine }
    }

    property real springTime: 0.7
    readonly property real springScale: springTime >= 0.7 ? 1 : 1 + Math.exp(-7.746 * springTime) * 0.13176 * Math.sin(37.947 * springTime)
    property bool ready: false

    Component.onCompleted: ready = true
    onSelectedChanged: {
        if (selected && ready) {
            spring.restart();
        }
    }

    NumberAnimation {
        id: spring
        target: option
        property: "springTime"
        from: 0
        to: 0.7
        duration: 700
    }

    component Quarter: Rectangle {
        width: parent.width / 2
        height: parent.height / 2
        Behavior on color {
            ColorAnimation { duration: 500; easing.type: Easing.InOutSine }
        }
    }

    background: Item {
        scale: option.springScale

        RoundedClip {
            id: pie
            x: option.stroke * 2
            y: x
            width: option.width - 2 * x
            height: option.height - 2 * x
            radius: width / 2 * (1 - 0.25 * option.progress)

            Quarter { color: option.colours[0] }
            Quarter { x: parent.width / 2; color: option.colours[1] }
            Quarter { y: parent.height / 2; color: option.colours[2] }
            Quarter { x: parent.width / 2; y: parent.height / 2; color: option.colours[3] }

            MStateLayer {
                radius: pie.radius
                color: M3.surfaceContent
                hovered: option.hovered
                pressed: option.pressed
                focused: option.visualFocus
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: (width - option.stroke) / 2 * (1 - 0.25 * option.progress) + option.stroke / 2
            color: "transparent"
            border.width: option.stroke
            border.color: M3.withAlpha(M3.primary, option.progress)
        }
    }
    contentItem: Item {}
}
