/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kernora.m3

Rectangle {
    id: tabs

    property var model: []
    property string current: ""

    signal picked(string id)

    implicitWidth: row.implicitWidth + 24
    implicitHeight: row.implicitHeight + 16
    radius: height / 2
    color: M3.surfaceBright

    Row {
        id: row
        x: 12
        y: 8
        spacing: 8

        Repeater {
            model: tabs.model

            delegate: Item {
                id: tab

                required property var modelData
                readonly property bool chosen: tabs.current === modelData.id
                property real reveal: chosen ? 1 : 0

                width: pill.width
                height: Math.max(48, pill.height)
                activeFocusOnTab: true
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData.text
                Accessible.selected: chosen
                Keys.onReturnPressed: tabs.picked(modelData.id)
                Keys.onSpacePressed: tabs.picked(modelData.id)

                Behavior on reveal {
                    NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
                }

                Rectangle {
                    id: pill
                    anchors.centerIn: parent
                    width: content.width + 32
                    height: Math.max(40, content.height + 20)
                    radius: height / 2
                    color: M3.withAlpha(M3.secondaryContainer, tab.reveal)

                    MStateLayer {
                        radius: pill.radius
                        color: M3.surfaceContent
                        hovered: tabMouse.containsMouse
                        pressed: tabMouse.pressed
                        focused: tab.activeFocus
                        pressPoint: Qt.point(tabMouse.mouseX, tabMouse.mouseY)
                    }

                    Row {
                        id: content
                        anchors.centerIn: parent

                        Item {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28 * tab.reveal
                            height: 20
                            visible: width > 0.5 && (tab.modelData.icon || "").length > 0
                            opacity: tab.reveal

                            MIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                size: 20
                                scale: tab.reveal
                                source: tab.modelData.icon || ""
                                color: M3.surfaceContent
                            }
                        }
                        MText {
                            anchors.verticalCenter: parent.verticalCenter
                            role: "labelLarge"
                            color: M3.surfaceContent
                            text: tab.modelData.text
                        }
                    }
                }

                MouseArea {
                    id: tabMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: tabs.picked(tab.modelData.id)
                }
            }
        }
    }
}
