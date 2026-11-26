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

    property string tab: "style"
    property int preset: MClockStyle.defaultPreset
    property bool round: true
    property string colour: "default"
    property int tone: MClockStyle.defaultTone
    property bool large: true
    property var themeColours: []

    signal presetPicked(int value)
    signal colourPicked(string id)
    signal tonePicked(int value)
    signal largePicked(bool on)

    readonly property var colourNames: ({
        "GRAY": i18n("Grey"),
        "RED": i18n("Red"),
        "ORANGE": i18n("Orange"),
        "YELLOW": i18n("Yellow"),
        "GREEN": i18n("Green"),
        "BLUE": i18n("Blue"),
        "INDIGO": i18n("Indigo"),
        "VIOLET": i18n("Violet"),
        "TEAL": i18n("Teal")
    })

    component SheetTitle: MText {
        x: 20
        width: parent ? parent.width - 40 : 0
        font.family: M3.typeface
        font.pixelSize: 20
        color: M3.surfaceContent
        wrapMode: Text.Wrap
    }
    component SheetSubtitle: MText {
        x: 20
        width: parent ? parent.width - 40 : 0
        font.family: M3.typeface
        font.pixelSize: 14
        color: M3.surfaceVariantContent
        wrapMode: Text.Wrap
    }

    Rectangle {
        width: sheet.width
        height: content.height + 40
        radius: 28
        color: M3.surfaceBright

        Item {
            id: content
            y: 20
            width: parent.width
            height: sheet.tab === "style" ? styleContent.height : sheet.tab === "colour" ? colourContent.height : sizeContent.height

            Column {
                id: styleContent
                width: parent.width
                visible: sheet.tab === "style"

                Row {
                    x: 20
                    spacing: 8

                    IconTile {
                        size: 80
                        selected: true
                        text: i18n("Clock face option %1", i18n("Digital default"))

                        MClock {
                            anchors.centerIn: parent
                            ticking: false
                            now: new Date(2026, 0, 1, 10, 30)
                            use24: true
                            fontSize: 27
                            preset: sheet.preset
                            round: sheet.round
                            colour: M3.primaryFixedContent
                        }
                    }
                }

                Item {
                    width: 1
                    height: 10
                }

                MText {
                    x: 20
                    topPadding: 8
                    role: "labelMedium"
                    font.pixelSize: 12
                    color: M3.surfaceVariantContent
                    text: i18n("Clock face width")
                }

                Item {
                    width: 1
                    height: 7
                }

                MSlider {
                    x: 20
                    width: parent.width - 40
                    text: i18n("Clock face width")
                    from: 0
                    to: MClockStyle.presets.length - 1
                    stepSize: 1
                    trackHeight: 16
                    value: sheet.preset
                    formatValue: v => String(Math.round(v) + 1)
                    onMoved: value => sheet.presetPicked(Math.round(value))
                }
            }

            Column {
                id: colourContent
                width: parent.width
                visible: sheet.tab === "colour"

                SheetTitle {
                    text: i18n("Clock color")
                }
                SheetSubtitle {
                    text: i18n("Match the wallpaper theme or choose your own color")
                }

                Item {
                    width: 1
                    height: 16
                }

                Flickable {
                    width: parent.width
                    height: 54
                    contentWidth: colourRow.width + 40
                    contentHeight: height
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    Row {
                        id: colourRow
                        x: 20
                        spacing: 8

                        ColourOption {
                            name: i18n("Default")
                            colours: sheet.themeColours
                            selected: sheet.colour === "default"
                            onClicked: sheet.colourPicked("default")
                        }

                        Repeater {
                            model: MClockStyle.colours

                            delegate: ColourOption {
                                required property var modelData
                                name: sheet.colourNames[modelData.id] || modelData.id
                                colours: [modelData.colour, modelData.colour, modelData.colour, modelData.colour]
                                selected: sheet.colour === modelData.id
                                onClicked: sheet.colourPicked(modelData.id)
                            }
                        }
                    }
                }

                Item {
                    width: 1
                    height: 20
                }

                MSlider {
                    x: 20
                    width: parent.width - 40
                    text: i18n("Clock color")
                    from: 0
                    to: 100
                    stepSize: 1
                    stepDots: false
                    trackHeight: 16
                    enabled: sheet.colour !== "default"
                    value: sheet.tone
                    onMoved: value => sheet.tonePicked(Math.round(value))
                }
            }

            Item {
                id: sizeContent
                width: parent.width
                height: Math.max(sizeTexts.implicitHeight, sizeSwitch.height)
                visible: sheet.tab === "size"

                Column {
                    id: sizeTexts
                    anchors.left: parent.left
                    anchors.right: sizeSwitch.left
                    anchors.rightMargin: 16 - 20
                    anchors.verticalCenter: parent.verticalCenter

                    SheetTitle {
                        text: i18n("Large")
                    }
                    SheetSubtitle {
                        text: i18n("Shown when notifications aren't visible")
                    }
                }
                MSwitch {
                    id: sizeSwitch
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    text: i18n("Large")
                    checked: sheet.large
                    onToggled: sheet.largePicked(checked)
                }
                MouseArea {
                    anchors.left: parent.left
                    anchors.right: sizeSwitch.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sizeSwitch.toggle()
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
                { id: "style", text: i18n("Style"), icon: "clock" },
                { id: "colour", text: i18n("Color"), icon: "color-picker" },
                { id: "size", text: i18n("Size"), icon: "preferences-desktop-font" }
            ]
            onPicked: id => sheet.tab = id
        }
    }
}
