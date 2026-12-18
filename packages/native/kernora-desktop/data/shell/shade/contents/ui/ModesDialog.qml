/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    title: i18n("Modes")
    bodyMargin: 24
    titleHeight: 32
    titleCentred: true
    composeButtons: true
    confirmFirst: true
    footGap: 32
    neutralText: i18n("Settings")
    buttonRole: "labelLarge"
    onNeutralClicked: {
        backend.openSettings("notifications");
        requestClose();
    }

    Item {
        id: mode
        readonly property bool on: page.backend.dndOn
        readonly property color content: on ? M3.primaryContent : M3.surfaceVariantContent
        width: parent.width
        height: 72
        activeFocusOnTab: true
        Accessible.role: Accessible.CheckBox
        Accessible.name: i18n("Do Not Disturb")
        Accessible.checkable: true
        Accessible.checked: on
        Accessible.onPressAction: page.backend.toggleDnd()
        Keys.onSpacePressed: page.backend.toggleDnd()
        Keys.onReturnPressed: page.backend.toggleDnd()

        Rectangle {
            id: shape
            anchors.fill: parent
            radius: 16
            color: mode.on ? M3.primary : M3.surfaceContainerHighest
            Behavior on color {
                ColorAnimation {
                    duration: M3.durationShort4
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }

            MIcon {
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                source: "kernora-tile-dnd-on"
                size: 24
                color: mode.content
            }
            Column {
                x: 52
                width: parent.width - x - 16
                anchors.verticalCenter: parent.verticalCenter

                MText {
                    width: parent.width
                    role: "plainLabelLarge"
                    color: mode.content
                    text: i18n("Do Not Disturb")
                }
                MText {
                    width: parent.width
                    role: "plainBodyMedium"
                    color: mode.content
                    text: mode.on ? i18nc("state of a mode", "On") : i18nc("state of a mode", "Off")
                }
            }
            MStateLayer {
                radius: shape.radius
                color: mode.content
                pressedOpacity: 0.06
                hovered: modeMouse.containsMouse
                pressed: modeMouse.pressed
                focused: mode.activeFocus
                pressPoint: Qt.point(modeMouse.mouseX, modeMouse.mouseY)
            }
            MouseArea {
                id: modeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: page.backend.toggleDnd()
            }
        }
    }
}
