/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kernora.m3
import org.kernora.ui

Column {
    id: sheet

    property bool themed: false
    property bool original: false
    property string tab: "style"

    signal pickThemed(bool on)
    signal pickOriginal(bool on)

    Rectangle {
        width: sheet.width
        height: options.height + 40
        radius: 28
        color: M3.surfaceBright

        Row {
            id: options
            y: 20
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

            IconTile {
                visible: sheet.tab === "style"
                label: i18n("Default")
                selected: !sheet.themed
                onClicked: sheet.pickThemed(false)

                AppGlyph {
                    anchors.centerIn: parent
                    original: sheet.original
                }
            }
            IconTile {
                visible: sheet.tab === "style"
                label: i18n("Themed")
                selected: sheet.themed
                enabled: !sheet.original
                onClicked: sheet.pickThemed(true)

                AppGlyph {
                    anchors.centerIn: parent
                    themed: true
                    original: sheet.original
                }
            }
            IconTile {
                visible: sheet.tab === "shape"
                size: 64
                text: i18n("Circle")
                selected: !sheet.original
                onClicked: sheet.pickOriginal(false)

                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 36
                    radius: 18
                    color: M3.surfaceContent
                }
            }
            IconTile {
                visible: sheet.tab === "shape"
                size: 64
                text: i18n("Original")
                selected: sheet.original
                onClicked: sheet.pickOriginal(true)

                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 36
                    radius: 8
                    color: M3.surfaceContent
                }
            }
        }
    }

    Item {
        width: sheet.width
        height: tabs.height + 16

        SheetTabs {
            id: tabs
            anchors.centerIn: parent
            current: sheet.tab
            model: [
                { id: "style", text: i18n("Style"), icon: "kernora-tiles-edit" },
                { id: "shape", text: i18n("Shape"), icon: "kernora-shapes" }
            ]
            onPicked: id => sheet.tab = id
        }
    }
}
