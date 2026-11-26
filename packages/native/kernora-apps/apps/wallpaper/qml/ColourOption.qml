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
        NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
    }

    background: Item {
        RoundedClip {
            id: pie
            x: option.stroke * 2
            y: x
            width: option.width - 2 * x
            height: option.height - 2 * x
            radius: width / 2 * (1 - 0.25 * option.progress)

            Rectangle { width: parent.width / 2; height: parent.height / 2; color: option.colours[0] }
            Rectangle { x: parent.width / 2; width: parent.width / 2; height: parent.height / 2; color: option.colours[1] }
            Rectangle { y: parent.height / 2; width: parent.width / 2; height: parent.height / 2; color: option.colours[2] }
            Rectangle { x: parent.width / 2; y: parent.height / 2; width: parent.width / 2; height: parent.height / 2; color: option.colours[3] }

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
