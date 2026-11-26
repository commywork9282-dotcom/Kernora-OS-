/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kernora.m3

Column {
    id: sheet

    property string tab: "start"
    property string start: "dnd"
    property string end: "mute"

    signal picked(string slot, string kind)

    readonly property string current: tab === "start" ? start : end
    readonly property var options: [
        { kind: "none", icon: "kernora-link-off", label: i18n("None") },
        { kind: "dnd", icon: "do-not-disturb", label: i18n("Do Not Disturb") },
        { kind: "mute", icon: "audio-volume-muted", label: i18n("Mute") }
    ]

    function iconOf(kind: string): string {
        const found = options.find(o => o.kind === kind);
        return found ? found.icon : "kernora-link-off";
    }

    Rectangle {
        width: sheet.width
        height: grid.height + 40
        radius: 28
        color: M3.surfaceBright

        Row {
            id: grid
            y: 20
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

            Repeater {
                model: sheet.options

                delegate: IconTile {
                    id: option

                    required property var modelData

                    size: 64
                    label: modelData.label
                    selected: sheet.current === modelData.kind
                    onClicked: sheet.picked(sheet.tab, modelData.kind)

                    MIcon {
                        anchors.centerIn: parent
                        size: 24
                        source: option.modelData.icon
                        color: option.selected ? M3.primaryFixedContent : M3.surfaceContent
                    }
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
                { id: "start", text: i18n("Left shortcut"), icon: sheet.iconOf(sheet.start) },
                { id: "end", text: i18n("Right shortcut"), icon: sheet.iconOf(sheet.end) }
            ]
            onPicked: id => sheet.tab = id
        }
    }
}
