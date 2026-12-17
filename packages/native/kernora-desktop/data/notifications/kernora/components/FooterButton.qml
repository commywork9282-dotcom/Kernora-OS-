/*
    SPDX-FileCopyrightText: 2024-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Templates as T

import org.kernora.m3

T.AbstractButton {
    id: button

    property string path: ""
    property string description: text
    property color fill: M3.surfaceContainerHigh

    readonly property bool hasGlyph: path !== ""

    implicitHeight: 48
    implicitWidth: 40 + (hasGlyph ? 20 : Math.ceil(label.implicitWidth))
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.TabFocus

    Accessible.name: description

    background: null

    contentItem: Item {
        Rectangle {
            id: pill
            anchors {
                fill: parent
                topMargin: 4
                bottomMargin: 4
            }
            radius: 20
            color: button.fill

            MStateLayer {
                radius: pill.radius
                color: M3.surfaceContent
                hovered: button.hovered
                pressed: button.pressed
                focused: button.visualFocus
                pressPoint: Qt.point(button.pressX, button.pressY - pill.y)
            }

            AospGlyph {
                anchors.centerIn: parent
                visible: button.hasGlyph
                size: 20
                path: button.path
                color: M3.surfaceContent
            }

            MText {
                id: label
                anchors {
                    verticalCenter: parent.verticalCenter
                    left: parent.left
                    right: parent.right
                    leftMargin: 20
                    rightMargin: 20
                }
                visible: !button.hasGlyph
                role: "titleMediumEmphasized"
                color: M3.surfaceContent
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                maximumLineCount: 1
                text: button.text
            }
        }
    }
}
