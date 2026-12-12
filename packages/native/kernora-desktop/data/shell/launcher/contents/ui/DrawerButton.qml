/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: root

    property bool active: false

    signal pressed()
    signal clicked()

    implicitWidth: 48
    implicitHeight: 48

    Accessible.role: Accessible.Button
    Accessible.name: i18n("Applications")

    Item {
        id: button
        anchors.centerIn: parent
        width: 48
        height: 48

        MStateLayer {
            radius: width / 2
            color: M3.surfaceContent
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            pressPoint: Qt.point(mouse.mouseX - button.x, mouse.mouseY - button.y)
        }

        Item {
            id: glyph
            x: 2
            y: 2
            width: 44
            height: 44
            scale: mouse.pressed ? 0.9 : 1

            Behavior on scale {
                NumberAnimation {
                    duration: M3.durationShort3
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }

            Repeater {
                model: [Qt.point(9.67, 9.68), Qt.point(23.9, 9.68), Qt.point(9.67, 23.91)]

                Rectangle {
                    required property point modelData
                    x: modelData.x
                    y: modelData.y
                    width: 9.77
                    height: 9.77
                    radius: width / 2
                    color: M3.surfaceVariantContent
                    antialiasing: true
                }
            }

            Rectangle {
                x: 23.91
                y: 23.91
                width: 9.76
                height: 9.76
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: M3.surfaceVariantContent
                antialiasing: true
            }

            Rectangle {
                x: 33.8 - width / 2
                y: 33.8 - height / 2
                width: 6.37
                height: 2
                rotation: 45
                color: M3.surfaceVariantContent
                antialiasing: true
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onPressed: root.pressed()
        onClicked: root.clicked()
    }
}
