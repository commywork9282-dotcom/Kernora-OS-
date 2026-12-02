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

    property string iconStyle: "default"
    property string shape: "circle"
    property bool original: false
    property string tab: "style"
    readonly property var styles: [
        { id: "default", text: i18n("Default") },
        { id: "minimal", text: i18n("Minimal") }
    ]
    readonly property var shapes: [
        { id: "circle", text: i18n("Circle") },
        { id: "square", text: i18n("Square") },
        { id: "four_sided_cookie", text: i18n("Four-sided cookie") },
        { id: "seven_sided_cookie", text: i18n("Seven-sided cookie") },
        { id: "arch", text: i18n("Arch") }
    ]

    property string shown: "style"
    property real switchFrom: 0
    property real switchTo: 0
    property real switching: 1

    signal pickStyle(string style)
    signal pickShape(string shape)
    signal pickOriginal()

    function heightOf(id: string): real {
        return (id === "shape" ? shapeRow.height : styleRow.height) + 40;
    }

    Component.onCompleted: shown = tab

    onTabChanged: {
        switcher.stop();
        switchFrom = card.height;
        switchTo = heightOf(tab);
        switching = 0;
        switcher.start();
    }

    NumberAnimation {
        id: switcher
        target: sheet
        property: "switching"
        from: 0
        to: 1
        duration: 200
        easing.type: Easing.InOutSine
        onFinished: sheet.shown = sheet.tab
    }

    Rectangle {
        id: card
        width: sheet.width
        height: sheet.switching < 1 ? sheet.switchFrom + (sheet.switchTo - sheet.switchFrom) * sheet.switching : sheet.heightOf(sheet.shown)
        radius: 28
        color: M3.surfaceBright
        clip: true

        Row {
            id: styleRow
            y: 20
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            enabled: sheet.shown === "style"
            opacity: sheet.shown !== "style" ? 0 : sheet.tab === "style" ? 1 : 1 - sheet.switching

            Repeater {
                model: sheet.styles

                delegate: IconTile {
                    id: styleTile

                    required property var modelData

                    label: modelData.text
                    singleLine: true
                    selected: !sheet.original && sheet.iconStyle === modelData.id
                    onClicked: sheet.pickStyle(modelData.id)

                    StyledIcon {
                        anchors.centerIn: parent
                        size: 54
                        names: ["librewolf", "org.kernora.files"]
                        iconStyle: styleTile.modelData.id
                        shape: sheet.shape
                    }
                }
            }
        }

        Row {
            id: shapeRow
            y: 20
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            enabled: sheet.shown === "shape"
            opacity: sheet.shown !== "shape" ? 0 : sheet.tab === "shape" ? 1 : 1 - sheet.switching

            Repeater {
                model: sheet.shapes

                delegate: IconTile {
                    id: shapeTile

                    required property var modelData

                    size: 64
                    text: modelData.text
                    selected: !sheet.original && sheet.shape === modelData.id
                    onClicked: sheet.pickShape(modelData.id)

                    IconShape {
                        anchors.centerIn: parent
                        size: 36
                        key: shapeTile.modelData.id
                        color: shapeTile.selected ? M3.primaryFixedContent : M3.surfaceContent
                    }
                }
            }

            IconTile {
                id: originalTile

                size: 64
                text: i18n("Original")
                selected: sheet.original
                onClicked: sheet.pickOriginal()

                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 36
                    radius: 8
                    color: originalTile.selected ? M3.primaryFixedContent : M3.surfaceContent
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
