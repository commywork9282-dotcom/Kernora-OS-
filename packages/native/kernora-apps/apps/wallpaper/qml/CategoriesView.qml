/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui

Flickable {
    id: view

    property var collections: []

    signal choosePhoto()
    signal openCollection(var collection)

    readonly property bool wide: width >= 800
    readonly property real edge: wide ? Math.max(127, (width - 1026) / 2) : 18
    readonly property real gap: wide ? 8 : 6
    readonly property real rowSpacing: wide ? 16 : 12
    readonly property real tileSize: Math.max(1, Math.round((width - edge * 2 - gap * 6) / 3))

    contentWidth: width
    contentHeight: column.height + (wide ? 24 : 16) + 16
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

    Column {
        id: column
        x: view.edge
        y: view.wide ? 24 : 16
        width: view.width - view.edge * 2

        Item {
            width: parent.width
            height: photoButton.height + 10 + 8

            Rectangle {
                id: photoButton
                anchors.horizontalCenter: parent.horizontalCenter
                width: photoRow.implicitWidth + 32
                height: 48
                radius: height / 2
                color: M3.primary
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: photoLabel.text
                Keys.onReturnPressed: view.choosePhoto()
                Keys.onSpacePressed: view.choosePhoto()

                Row {
                    id: photoRow
                    anchors.centerIn: parent
                    spacing: 8

                    MIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        size: 24
                        source: "kernora-photos"
                        color: M3.primaryContent
                    }
                    MText {
                        id: photoLabel
                        anchors.verticalCenter: parent.verticalCenter
                        role: "labelLarge"
                        color: M3.primaryContent
                        text: i18n("Choose a photo")
                    }
                }
                MStateLayer {
                    radius: photoButton.radius
                    color: M3.primaryContent
                    hovered: photoMouse.containsMouse
                    pressed: photoMouse.pressed
                    focused: photoButton.activeFocus
                    pressPoint: Qt.point(photoMouse.mouseX, photoMouse.mouseY)
                }
                MouseArea {
                    id: photoMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: view.choosePhoto()
                }
            }
        }

        MText {
            width: parent.width
            bottomPadding: 10
            leftPadding: view.gap
            role: "titleMedium"
            color: M3.surfaceContent
            text: i18n("Collections")
        }

        Flow {
            width: parent.width

            Repeater {
                model: view.collections

                delegate: Item {
                    id: tile

                    required property var modelData

                    width: view.tileSize + view.gap * 2
                    height: card.height + 6 + label.height + view.rowSpacing

                    Thumbnail {
                        id: card
                        x: view.gap
                        width: view.tileSize
                        height: view.tileSize
                        radius: 20
                        name: tile.modelData.name
                        image: tile.modelData.live ? "" : (tile.modelData.items[0].preview || tile.modelData.items[0].image)
                        scene: tile.modelData.live ? tile.modelData.items[0].scene : ""
                        onClicked: view.openCollection(tile.modelData)
                    }
                    MText {
                        id: label
                        anchors.top: card.bottom
                        anchors.topMargin: 6
                        x: view.gap
                        width: view.tileSize
                        height: Math.max(16, implicitHeight)
                        horizontalAlignment: Text.AlignHCenter
                        role: "labelMedium"
                        color: M3.surfaceContent
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        text: tile.modelData.name
                    }
                }
            }
        }
    }
}
