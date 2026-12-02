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
        NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
    }

    background: Item {
        Rectangle {
            id: back
            width: tile.size
            height: tile.size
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
            width: tile.singleLine ? Math.min(Math.max(tile.size, implicitWidth), tile.size + 8) : tile.size
            visible: tile.label.length > 0
            horizontalAlignment: Text.AlignHCenter
            role: "bodySmall"
            font.pixelSize: 12
            font.letterSpacing: tile.singleLine ? 0 : M3.bodySmall.letterSpacing
            color: M3.surfaceContent
            wrapMode: tile.singleLine ? Text.NoWrap : Text.Wrap
            text: tile.label
        }
    }
    contentItem: Item {}
}
