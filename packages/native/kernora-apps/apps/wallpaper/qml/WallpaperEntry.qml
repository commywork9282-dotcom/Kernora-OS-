/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kernora.m3
import org.kernora.ui

Rectangle {
    id: entry

    property var items: []

    signal picked(var item)
    signal viewAll()

    readonly property real itemSpacing: 4
    readonly property int count: carousel.width >= 80 * 5 + itemSpacing * 4 ? 5 : 3
    readonly property bool wideFirst: count === 3 && 80 * 3 + itemSpacing * 2 > carousel.width

    implicitHeight: column.implicitHeight + 32
    color: M3.surfaceBright
    topLeftRadius: 42
    topRightRadius: 42
    bottomLeftRadius: 28
    bottomRightRadius: 28

    Column {
        id: column
        x: 16
        y: 16
        width: parent.width - 32

        Item {
            width: parent.width
            height: 90

            Row {
                id: carousel
                width: parent.width - viewAll.width - 4
                height: parent.height
                spacing: entry.itemSpacing

                Repeater {
                    model: entry.items.slice(0, entry.count)

                    delegate: Item {
                        id: tile

                        required property var modelData
                        required property int index
                        readonly property real unit: (carousel.width - entry.itemSpacing * (entry.count - 1)) / (entry.count + (entry.wideFirst ? 1 : 0))

                        width: entry.wideFirst && index === 0 ? unit * 2 : unit
                        height: carousel.height
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.name || ""

                        RoundedClip {
                            anchors.fill: parent
                            radius: 28

                            Rectangle {
                                anchors.fill: parent
                                color: M3.surfaceContainerHigh
                            }
                            Image {
                                anchors.fill: parent
                                source: tile.modelData.preview || tile.modelData.image || ""
                                sourceSize: Qt.size(width * 2, height * 2)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                            MStateLayer {
                                radius: 28
                                color: "white"
                                hovered: tileMouse.containsMouse
                                pressed: tileMouse.pressed
                                pressPoint: Qt.point(tileMouse.mouseX, tileMouse.mouseY)
                            }
                        }
                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: entry.picked(tile.modelData)
                        }
                    }
                }
            }

            Rectangle {
                id: viewAll
                anchors.right: parent.right
                width: 100
                height: parent.height
                radius: 28
                color: M3.surfaceContainer
                Accessible.role: Accessible.Button
                Accessible.name: viewAllLabel.text

                MText {
                    id: viewAllLabel
                    anchors.fill: parent
                    anchors.margins: 8
                    horizontalAlignment: Text.AlignHCenter
                    role: "labelLargeEmphasized"
                    font.pixelSize: 16
                    color: M3.primary
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    text: i18n("View all")
                }
                MStateLayer {
                    radius: 28
                    color: M3.primary
                    hovered: viewAllMouse.containsMouse
                    pressed: viewAllMouse.pressed
                    pressPoint: Qt.point(viewAllMouse.mouseX, viewAllMouse.mouseY)
                }
                MouseArea {
                    id: viewAllMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: entry.viewAll()
                }
            }
        }

        MText {
            width: parent.width
            height: 48
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            role: "labelLargeEmphasized"
            font.pixelSize: 16
            color: M3.surfaceContent
            text: i18n("Wallpapers")
        }
    }
}
