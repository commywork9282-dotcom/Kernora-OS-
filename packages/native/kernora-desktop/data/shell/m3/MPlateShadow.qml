/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects

Item {
    id: root

    property real radius: 28
    readonly property real reach: 36

    Item {
        id: caster
        anchors.fill: parent
        anchors.margins: -root.reach
        visible: false
        layer.enabled: root.visible

        Rectangle {
            x: root.reach
            y: root.reach + 5
            width: root.width
            height: root.height
            radius: root.radius
            color: M3.shadow
        }
    }
    Item {
        id: hole
        anchors.fill: caster
        visible: false
        layer.enabled: root.visible

        Rectangle {
            x: root.reach
            y: root.reach
            width: root.width
            height: root.height
            radius: root.radius
        }
    }
    MultiEffect {
        anchors.fill: caster
        source: caster
        autoPaddingEnabled: false
        blurEnabled: true
        blurMax: 32
        blur: 1
        maskEnabled: true
        maskSource: hole
        maskInverted: true
        opacity: 0.23
    }
}
