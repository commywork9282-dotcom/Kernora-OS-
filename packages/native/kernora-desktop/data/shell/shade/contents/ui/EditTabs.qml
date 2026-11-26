/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"

Rectangle {
    id: tabs

    property string current: "tiles"

    signal picked(string tab)

    readonly property color selectedColor: M3.withAlpha(M3.surfaceContent, M3.dark ? 0.16 : 0.08)

    implicitWidth: row.implicitWidth + 14
    implicitHeight: 60
    radius: height / 2
    color: M3.surface

    component LayoutGlyph: Item {
        id: glyph
        property color color: M3.primary
        width: 24
        height: 24

        Rectangle { x: 2; y: 4; width: 7; height: 7; radius: 1; color: glyph.color }
        Rectangle { x: 11; y: 4; width: 11; height: 7; radius: 1; color: glyph.color }
        Rectangle { x: 2; y: 13; width: 11; height: 7; radius: 1; color: glyph.color }
        Rectangle { x: 15; y: 13; width: 7; height: 7; radius: 1; color: glyph.color }
    }

    Row {
        id: row
        x: 7
        y: 8
        height: parent.height - 16

        Repeater {
            model: [
                { id: "tiles", text: i18n("Edit") },
                { id: "layout", text: i18n("Layout") }
            ]

            delegate: Item {
                id: tab

                required property var modelData
                readonly property bool chosen: tabs.current === modelData.id
                property real reveal: chosen ? 1 : 0

                width: 5 + 16 + iconSlot.width + label.implicitWidth + 16 + 5
                height: row.height
                activeFocusOnTab: true
                Accessible.role: Accessible.PageTab
                Accessible.name: label.text
                Accessible.selected: chosen
                Keys.onReturnPressed: tabs.picked(modelData.id)
                Keys.onSpacePressed: tabs.picked(modelData.id)

                Behavior on reveal {
                    NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
                }

                Rectangle {
                    id: pill
                    x: 5
                    width: parent.width - 10
                    height: parent.height
                    radius: height / 2
                    color: tabs.selectedColor
                    opacity: tab.reveal
                }

                MStateLayer {
                    anchors.fill: pill
                    radius: pill.radius
                    color: M3.primary
                    hovered: tabMouse.containsMouse
                    pressed: tabMouse.pressed
                    focused: tab.activeFocus
                    pressPoint: Qt.point(tabMouse.mouseX - 5, tabMouse.mouseY)
                }

                Row {
                    anchors.centerIn: parent

                    Item {
                        id: iconSlot
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32 * tab.reveal
                        height: 24
                        opacity: tab.reveal
                        visible: width > 0.5

                        Item {
                            width: 24
                            height: 24
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            scale: tab.reveal

                            MIcon {
                                anchors.fill: parent
                                visible: tab.modelData.id === "tiles"
                                size: 24
                                source: "kernora-tiles-edit"
                                color: M3.primary
                            }
                            LayoutGlyph {
                                visible: tab.modelData.id === "layout"
                            }
                        }
                    }

                    MText {
                        id: label
                        anchors.verticalCenter: parent.verticalCenter
                        role: "bodyMedium"
                        color: M3.primary
                        text: tab.modelData.text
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
