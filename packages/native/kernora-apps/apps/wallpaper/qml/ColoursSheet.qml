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

    property var wallpaperColours: []
    property var colours: []
    property string colour
    property string source
    property bool dark: false
    property string tab: wallpaperColours.length > 0 ? "wallpaper" : "basic"

    signal pick(string id, string source)
    signal darkPicked(bool on)

    readonly property var shown: tab === "wallpaper" ? wallpaperColours : colours
    readonly property var pairs: {
        const result = [];
        for (let i = 0; i < shown.length; i += 2) {
            result.push(shown.slice(i, i + 2));
        }
        return result;
    }

    Rectangle {
        width: sheet.width
        height: content.implicitHeight + 40
        radius: 28
        color: M3.surfaceBright

        Column {
            id: content
            y: 20
            width: parent.width

            MText {
                x: 20
                width: parent.width - 40
                horizontalAlignment: Text.AlignHCenter
                role: "bodySmall"
                font.pixelSize: 12
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                text: sheet.tab === "wallpaper" ? i18n("Icons, text, and more match colors in your wallpaper")
                                                : i18n("Choose any color for your icons, clock, and more")
            }

            Item {
                width: parent.width
                height: 16
            }

            Flickable {
                width: parent.width
                height: 54 * 2
                contentWidth: row.width + 40
                contentHeight: height
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Row {
                    id: row
                    x: 20
                    spacing: 8

                    Repeater {
                        model: sheet.pairs

                        delegate: Column {
                            id: pair
                            required property var modelData

                            Repeater {
                                model: pair.modelData

                                delegate: ColourOption {
                                    required property var modelData
                                    name: modelData.name
                                    colours: sheet.dark ? modelData.previewDark || [] : modelData.previewLight || []
                                    selected: sheet.colour === modelData.id && sheet.source === (sheet.tab === "wallpaper" ? "wallpaper" : "preset")
                                    onClicked: sheet.pick(modelData.id, sheet.tab === "wallpaper" ? "wallpaper" : "preset")
                                }
                            }
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: 12
            }

            Item {
                x: 20
                width: parent.width - 40
                height: Math.max(48, darkLabel.implicitHeight)

                MText {
                    id: darkLabel
                    anchors.left: parent.left
                    anchors.right: darkSwitch.left
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    role: "titleMedium"
                    font.pixelSize: 16
                    font.weight: 500
                    color: M3.surfaceContent
                    text: i18n("Dark theme")
                }
                MSwitch {
                    id: darkSwitch
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: darkLabel.text
                    checked: sheet.dark
                    onToggled: sheet.darkPicked(checked)
                }
                MouseArea {
                    anchors.left: parent.left
                    anchors.right: darkSwitch.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    cursorShape: Qt.PointingHandCursor
                    onClicked: darkSwitch.toggle()
                }
            }
        }
    }

    Item {
        width: sheet.width
        height: tabs.visible ? tabs.height + 16 : 8

        SheetTabs {
            id: tabs
            anchors.centerIn: parent
            current: sheet.tab
            visible: sheet.wallpaperColours.length > 0
            model: [
                { id: "wallpaper", text: i18n("Wallpaper colors"), icon: "preferences-desktop-wallpaper" },
                { id: "basic", text: i18n("Basic colors"), icon: "preferences-desktop-color" }
            ]
            onPicked: id => sheet.tab = id
        }
    }
}
