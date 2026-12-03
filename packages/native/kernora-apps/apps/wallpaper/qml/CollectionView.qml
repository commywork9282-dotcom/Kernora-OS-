/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3

GridView {
    id: view

    property var collection: null
    property var isApplied: item => false

    signal picked(var item)

    readonly property int columns: width >= 820 ? 5 : 3
    readonly property real side: Math.max(32, (width - 1216) / 2)

    leftMargin: side
    rightMargin: side
    bottomMargin: 16
    cellWidth: Math.floor((width - side * 2) / columns)
    cellHeight: cellWidth
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.VerticalFlick
    clip: true
    model: collection ? collection.items : []

    QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

    delegate: Item {
        id: cell

        required property var modelData

        width: view.cellWidth
        height: view.cellHeight

        Thumbnail {
            anchors.fill: parent
            anchors.margins: 4
            radius: 20
            name: cell.modelData.name
            image: cell.modelData.scene ? "" : (cell.modelData.preview || cell.modelData.image)
            scene: cell.modelData.scene || ""
            applied: view.isApplied(cell.modelData)
            onClicked: view.picked(cell.modelData)
        }
    }
}
