/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3

QQC2.AbstractButton {
    id: tile

    property bool selected: false
    property string label
    property bool singleLine: false
    property real size: 80
    property real progress: selected ? 1 : 0
    default property alias content: holder.data

    implicitWidth: size
    implicitHeight: size + (label.length > 0 ? 8 + caption.implicitHeight : 0)
    opacity: enabled ? 1 : 0.38
    Accessible.name: label
    QQC2.ToolTip.visible: hovered && label.length === 0 && text.length > 0
    QQC2.ToolTip.text: text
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
        target: tile
        property: "springTime"
        from: 0
        to: 0.7
        duration: 700
    }

    background: Item {
        Rectangle {
            id: back
            width: tile.size
            height: tile.size
            scale: tile.springScale
            radius: tile.size / 2 * (1 - 0.25 * tile.progress)
            color: Qt.tint(M3.surfaceContainerHigh, M3.withAlpha(M3.primaryFixed, tile.progress))

            MStateLayer {
                radius: back.radius
                color: M3.surfaceContent
                hovered: tile.hovered
                pressed: tile.pressed
                focused: tile.visualFocus
            }
        }
        Item {
            id: holder
            width: tile.size
            height: tile.size
        }
        MText {
            id: caption
            x: (tile.size - width) / 2
            y: tile.size + 8
            width: tile.singleLine ? Math.min(Math.max(tile.size, implicitWidth), tile.size + 8) : tile.size + 8
            visible: tile.label.length > 0
            horizontalAlignment: Text.AlignHCenter
            role: "bodySmall"
            font.pixelSize: 12
            font.letterSpacing: tile.singleLine ? 0 : M3.bodySmall.letterSpacing
            color: M3.surfaceContent
            wrapMode: tile.singleLine ? Text.NoWrap : Text.Wrap
            maximumLineCount: 2
            elide: tile.singleLine ? Text.ElideNone : Text.ElideRight
            text: tile.label
        }
    }
    contentItem: Item {}
}
