/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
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
    property real growStart: 0
    property real growEnd: 0

    implicitWidth: 54
    implicitHeight: 54
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.RadioButton
    Accessible.name: name
    Accessible.checkable: true
    Accessible.checked: selected

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Item {
        Item {
            id: shape
            x: -option.growStart
            width: option.width + option.growStart + option.growEnd
            height: option.height

            Rectangle {
                anchors.fill: parent
                visible: option.selected
                radius: 18
                color: "transparent"
                border.width: 3
                border.color: M3.primary
                antialiasing: true
            }

            RoundedClip {
                id: pie
                anchors.fill: parent
                anchors.margins: 7
                radius: option.selected ? 12 : Math.min(width, height) / 2

                Rectangle {
                    width: Math.ceil(pie.width / 2)
                    height: pie.height / 2
                    color: option.colours[0]
                }
                Rectangle {
                    x: pie.width / 2
                    width: Math.ceil(pie.width / 2)
                    height: pie.height / 2
                    color: option.colours[1]
                }
                Rectangle {
                    y: pie.height / 2
                    width: Math.ceil(pie.width / 2)
                    height: pie.height / 2
                    color: option.colours[2]
                }
                Rectangle {
                    x: pie.width / 2
                    y: pie.height / 2
                    width: Math.ceil(pie.width / 2)
                    height: pie.height / 2
                    color: option.colours[3]
                }
                Rectangle {
                    anchors.fill: parent
                    visible: option.visualFocus
                    color: M3.withAlpha(M3.surfaceContent, 0.1)
                }
            }
        }
    }
    contentItem: Item {}
}
