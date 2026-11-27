/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2023 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    title: i18n("Color contrast")

    readonly property string level: Appearance.contrast

    component Glyph: Shape {
        id: glyph

        property string path
        property color colour
        property real size: 24

        width: size
        height: size
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: glyph.colour
            strokeColor: "transparent"
            scale: Qt.size(glyph.size / 24, glyph.size / 24)
            PathSvg { path: glyph.path }
        }
    }

    component Eye: Item {
        id: eye

        property string level: "standard"
        property real size: 48

        readonly property var tones: M3.dark
            ? { standard: [M3.accent1_700, M3.accent1_200], medium: [M3.accent1_400, M3.accent1_100], high: [M3.accent1_200, M3.accent1_50] }
            : { standard: [M3.accent1_100, M3.accent1_600], medium: [M3.accent1_500, M3.accent1_700], high: [M3.accent1_700, M3.accent1_900] }

        width: size
        height: size

        Glyph {
            size: eye.size
            colour: eye.tones[eye.level][0]
            path: "M12,4C7,4 2.73,7.11 1,11.5C2.73,15.89 7,19 12,19s9.27,-3.11 11,-7.5C21.27,7.11 17,4 12,4zM12,16c-2.48,0 -4.5,-2.02 -4.5,-4.5S9.52,7 12,7s4.5,2.02 4.5,4.5S14.48,16 12,16z"
        }
        Glyph {
            size: eye.size
            colour: eye.tones[eye.level][1]
            path: "M12,11.5m-2.7,0a2.7,2.7 0,1 1,5.4 0a2.7,2.7 0,1 1,-5.4 0"
        }
    }

    Text {
        width: parent.width
        leftPadding: 16
        rightPadding: 16
        text: i18n("Higher contrast makes text, buttons, and icons stand out more. Choose the contrast that looks best to you.")
        color: M3.surfaceVariantContent
        font.family: M3.typeface
        font.pixelSize: 14
        wrapMode: Text.WordWrap
        renderType: Text.QtRendering
    }

    Item {
        width: parent.width
        height: preview.height

        Rectangle {
            id: preview

            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, 412)
            height: bar.y + bar.height + 24
            radius: 20
            color: M3.surfaceContainerHigh

            Rectangle {
                x: 24
                width: parent.width - 48
                height: bar.y
                color: M3.surface
            }

            Text {
                id: caption
                anchors.horizontalCenter: parent.horizontalCenter
                y: 8
                text: i18n("Preview")
                color: M3.surfaceContent
                font.family: M3.typeface
                font.pixelSize: 14
                renderType: Text.QtRendering
            }

            Rectangle {
                id: email

                x: 36
                y: caption.y + caption.height + 16
                width: parent.width - 72
                height: attachment.y + attachment.height + 18
                radius: 12
                color: M3.surfaceContainerLow

                Rectangle {
                    id: group
                    x: 14
                    y: 14
                    width: 40
                    height: 40
                    radius: 20
                    color: M3.surfaceContainerHighest

                    Glyph {
                        anchors.centerIn: parent
                        colour: M3.secondary
                        path: "M15,8c0,-1.42 -0.5,-2.73 -1.33,-3.76C14.09,4.1 14.53,4 15,4c2.21,0 4,1.79 4,4s-1.79,4 -4,4c-0.43,0 -0.84,-0.09 -1.23,-0.21c-0.03,-0.01 -0.06,-0.02 -0.1,-0.03C14.5,10.73 15,9.42 15,8zM16.66,13.13C18.03,14.06 19,15.32 19,17v3h4v-3C23,14.82 19.42,13.53 16.66,13.13zM9,4c2.21,0 4,1.79 4,4s-1.79,4 -4,4s-4,-1.79 -4,-4S6.79,4 9,4zM9,13c2.67,0 8,1.34 8,4v3H1v-3C1,14.34 6.33,13 9,13z"
                    }
                }

                Row {
                    id: header
                    x: group.x + group.width + 8
                    y: 17
                    width: star.x - 10 - x

                    Text {
                        width: Math.min(implicitWidth, header.width / 2)
                        rightPadding: 10
                        text: i18n("Helen, Adam")
                        color: M3.surfaceContent
                        font.family: M3.typeface
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }
                    Rectangle {
                        width: Math.min(tag.implicitWidth + 8, header.width / 2)
                        height: tag.implicitHeight
                        radius: 4
                        color: M3.surfaceContainerHighest

                        Text {
                            id: tag
                            anchors.centerIn: parent
                            width: parent.width - 8
                            text: i18n("Follow up?")
                            color: M3.surfaceContent
                            font.family: M3.typeface
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            renderType: Text.QtRendering
                        }
                    }
                }
                Text {
                    id: date
                    x: header.x
                    y: header.y + header.height
                    text: i18n("2 days ago")
                    color: M3.surfaceVariantContent
                    font.family: M3.typeface
                    font.pixelSize: 11
                    renderType: Text.QtRendering
                }

                Rectangle {
                    id: star
                    x: parent.width - 14 - width
                    y: 14
                    width: 40
                    height: 40
                    radius: 20
                    color: M3.primary

                    Glyph {
                        anchors.centerIn: parent
                        colour: M3.primaryContent
                        path: "M12,17.27L18.18,21l-1.64,-7.03L22,9.24l-7.19,-0.61L12,2 9.19,8.63 2,9.24l5.46,4.73L5.82,21 12,17.27z"
                    }
                }

                Text {
                    id: subject
                    x: 14
                    y: Math.max(date.y + date.height, group.y + group.height) + 10
                    width: parent.width - 28
                    text: i18n("Business trip report")
                    color: M3.surfaceContent
                    font.family: M3.typeface
                    font.pixelSize: 16
                    elide: Text.ElideRight
                    renderType: Text.QtRendering
                }
                Text {
                    id: body
                    x: 14
                    y: subject.y + subject.height
                    width: parent.width - 28
                    bottomPadding: 8
                    text: i18n("For further assistance, please reach out to myself or Helen. This report will be")
                    color: M3.surfaceVariantContent
                    font.family: M3.typeface
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    renderType: Text.QtRendering
                }

                Rectangle {
                    id: attachment
                    x: 14
                    y: body.y + body.height
                    width: Math.min(file.x + file.implicitWidth + 10, edit.x - 10 - x)
                    height: 36
                    radius: 7
                    color: M3.tertiaryContainer

                    Glyph {
                        x: 8
                        y: 6
                        colour: M3.tertiaryContainerContent
                        path: "M19,3H5C3.9,3 3,3.9 3,5v14c0,1.1 0.9,2 2,2h14c1.1,0 2,-0.9 2,-2V5C21,3.9 20.1,3 19,3zM14,17H7v-2h7V17zM17,13H7v-2h10V13zM17,9H7V7h10V9z"
                    }
                    Text {
                        id: file
                        x: 38
                        width: parent.width - x - 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: i18n("Client Expenses")
                        color: M3.tertiaryContainerContent
                        font.family: M3.typeface
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }
                }

                Rectangle {
                    id: edit
                    x: parent.width - width
                    y: parent.height + 8 - height
                    width: 78
                    height: 78
                    radius: 24
                    color: M3.primaryContainer

                    Glyph {
                        anchors.centerIn: parent
                        colour: M3.primaryContainerContent
                        path: "M20.41,4.94l-1.35,-1.35c-0.78,-0.78 -2.05,-0.78 -2.83,0L3,16.82L3,21h4.18L20.41,7.77c0.79,-0.78 0.79,-2.05 0,-2.83zM6.41,19.06L5,19v-1.36l9.82,-9.82 1.41,1.41 -9.82,9.83z"
                    }
                }
            }

            Rectangle {
                id: bar

                x: 24
                y: email.y + email.height + 24
                width: parent.width - 48
                height: 72
                color: M3.surfaceContainer
                bottomLeftRadius: 20
                bottomRightRadius: 20

                Row {
                    anchors.fill: parent

                    Repeater {
                        model: [
                            { path: "M19,3H5C3.9,3 3,3.9 3,5v14c0,1.1 0.9,2 2,2h14c1.1,0 2,-0.9 2,-2V5C21,3.9 20.1,3 19,3zM19,5v9h-4.18c-0.41,1.16 -1.51,2 -2.82,2s-2.4,-0.84 -2.82,-2H5V5H19z", active: true },
                            { path: "M19,5v14L5,19L5,5h14m0,-2L5,3c-1.1,0 -2,0.9 -2,2v14c0,1.1 0.9,2 2,2h14c1.1,0 2,-0.9 2,-2L21,5c0,-1.1 -0.9,-2 -2,-2zM14,17L7,17v-2h7v2zM17,13L7,13v-2h10v2zM17,9L7,9L7,7h10v2z", active: false },
                            { path: "M20,2L4,2c-1.1,0 -2,0.9 -2,2v18l4,-4h14c1.1,0 2,-0.9 2,-2L22,4c0,-1.1 -0.9,-2 -2,-2zM20,16L4,16L4,4h16v12z", active: false }
                        ]

                        delegate: Item {
                            id: tab

                            required property var modelData

                            width: bar.width / 3
                            height: bar.height

                            Rectangle {
                                anchors.centerIn: parent
                                width: 60
                                height: 30
                                radius: 20
                                color: M3.secondaryContainer
                                visible: tab.modelData.active
                            }
                            Glyph {
                                anchors.centerIn: parent
                                colour: tab.modelData.active ? M3.secondaryContainerContent : M3.surfaceVariantContent
                                path: tab.modelData.path
                            }
                        }
                    }
                }
            }
        }
    }

    Item {
        width: parent.width
        height: choices.height + 16

        Row {
            id: choices
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 16

            Repeater {
                model: [
                    { id: "standard", label: i18nc("contrast level", "Default") },
                    { id: "medium", label: i18nc("contrast level", "Medium") },
                    { id: "high", label: i18nc("contrast level", "High") }
                ]

                delegate: Column {
                    id: choice

                    required property var modelData
                    readonly property bool selected: page.level === modelData.id

                    spacing: 4
                    activeFocusOnTab: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.label
                    Accessible.checked: selected
                    Accessible.onPressAction: pick()
                    Keys.onSpacePressed: pick()
                    Keys.onReturnPressed: pick()

                    function pick(): void {
                        if (!selected) {
                            Appearance.setContrast(modelData.id);
                        }
                    }

                    Item {
                        width: 90
                        height: 90

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: choice.selected ? 0 : 2
                            radius: 20
                            color: M3.surfaceContainerHighest
                            border.width: choice.selected ? 2 : 0
                            border.color: M3.secondary

                            MStateLayer {
                                radius: 20
                                color: M3.surfaceContent
                                hovered: area.containsMouse
                                pressed: area.pressed
                                focused: choice.activeFocus
                                pressPoint: Qt.point(area.mouseX, area.mouseY)
                            }
                        }
                        Eye {
                            anchors.centerIn: parent
                            level: choice.modelData.id
                        }
                        Glyph {
                            x: 57
                            y: 57
                            visible: choice.selected
                            colour: M3.primary
                            path: "M12,2C6.48,2 2,6.48 2,12s4.48,10 10,10c5.52,0 10,-4.48 10,-10S17.52,2 12,2zM10.59,16.6l-4.24,-4.24l1.41,-1.41l2.83,2.83l5.66,-5.66l1.41,1.41L10.59,16.6z"
                        }
                        MouseArea {
                            id: area
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: choice.pick()
                        }
                    }
                    Text {
                        width: 90
                        horizontalAlignment: Text.AlignHCenter
                        text: choice.modelData.label
                        color: M3.surfaceContent
                        font.family: M3.typeface
                        font.pixelSize: 14
                        renderType: Text.QtRendering
                    }
                }
            }
        }
    }

    Row {
        width: parent.width
        leftPadding: 16
        rightPadding: 16
        spacing: 16

        MIcon {
            size: 24
            source: "dialog-information"
            color: M3.surfaceVariantContent
        }
        Text {
            width: parent.width - 32 - 40
            text: i18n("Some apps may not support all color and text contrast settings")
            color: M3.surfaceVariantContent
            font.family: M3.typeface
            font.pixelSize: 14
            wrapMode: Text.WordWrap
            renderType: Text.QtRendering
        }
    }
}
