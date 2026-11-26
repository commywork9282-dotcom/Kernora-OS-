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
    property string face: "flex"
    property int preset: MClockStyle.defaultPreset
    property bool round: true
    property string colour: "default"
    property int tone: MClockStyle.defaultTone
    property bool large: true
    property var themeColours: []

    signal facePicked(string face)
    signal presetPicked(int value)
    signal colourPicked(string id)
    signal tonePicked(int value)
    signal largePicked(bool on)

    readonly property var faceNames: ({
        "flex": i18n("Digital default"),
        "overlap": i18n("Overlapping numbers"),
        "bignum": i18n("Analog with big numbers"),
        "handwritten": i18n("Handwritten"),
        "calligraphy": i18n("Calligraphy"),
        "inflate": i18n("Inflated"),
        "weather": i18n("Weather"),
        "growth": i18n("Growth"),
        "metro": i18n("Metro")
    })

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
        clip: true

        Behavior on height {
            NumberAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasized
            }
        }

        Item {
            id: content
            y: 20
            width: parent.width
            height: sheet.tab === "style" ? styleContent.height : sheet.tab === "colour" ? colourContent.height : sizeContent.height

            Column {
                id: styleContent
                width: parent.width
                visible: sheet.tab === "style"

                Flickable {
                    width: parent.width
                    height: 80
                    contentWidth: faceRow.width + 40
                    contentHeight: height
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    Row {
                        id: faceRow
                        x: 20
                        spacing: 8

                        Repeater {
                            model: MClockStyle.faces

                            delegate: IconTile {
                                id: option

                                required property string modelData

                                size: 80
                                selected: sheet.face === modelData
                                text: i18n("Clock face option %1", sheet.faceNames[modelData])
                                onClicked: sheet.facePicked(modelData)

                                Item {
                                    anchors.centerIn: parent
                                    width: 56
                                    height: 56

                                    MClock {
                                        readonly property real fit: Math.min(1, 52 / Math.max(1, implicitWidth), 52 / Math.max(1, implicitHeight))
                                        anchors.centerIn: parent
                                        width: option.modelData === "weather" ? 104 : implicitWidth
                                        height: option.modelData === "weather" ? 104 : implicitHeight
                                        scale: option.modelData === "weather" ? 0.5 : fit
                                        face: option.modelData
                                        ticking: false
                                        now: new Date(2026, 7, 17, 9, 30)
                                        use24: true
                                        fontSize: option.modelData === "weather" ? 44 : 27
                                        preset: sheet.preset
                                        round: sheet.round
                                        weather: ({ degrees: "21°", icon: "weather-clear" })
                                        mono: true
                                        colour: option.selected ? M3.primaryFixedContent : M3.surfaceContent
                                        cut: option.selected ? M3.primaryFixed : M3.surfaceContainerHigh
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    width: 1
                    height: 10
                    visible: sheet.face === "flex"
                }

                MText {
                    x: 20
                    visible: sheet.face === "flex"
                    topPadding: 8
                    role: "labelMedium"
                    font.pixelSize: 12
                    color: M3.surfaceVariantContent
                    text: i18n("Clock face width")
                }

                Item {
                    width: 1
                    height: 7
                    visible: sheet.face === "flex"
                }

                MSlider {
                    x: 20
                    width: parent.width - 40
                    visible: sheet.face === "flex"
                    text: i18n("Clock face width")
                    from: 0
                    to: MClockStyle.presets.length - 1
                    stepSize: 1
                    trackHeight: 16
                    wheelEnabled: false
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
                    wheelEnabled: false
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
