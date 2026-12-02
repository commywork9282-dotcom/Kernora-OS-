/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.kernora.m3
import org.kernora.ui

Item {
    id: preview

    property url image
    property url scene
    property real phase: 0.35
    property real radius: 16
    property bool dark: M3.dark
    property var swatch: ({})
    property string iconStyle: ""
    property string iconShape: "circle"
    property date now: new Date()
    readonly property real scaleFactor: width / Math.max(1, Screen.width)
    readonly property color bar: dark ? Qt.tint("#1d1e1b", M3.withAlpha(swatch.primary || M3.primary, 0.06))
                                      : Qt.tint("#fbfcf6", M3.withAlpha(swatch.primary || M3.primary, 0.06))
    readonly property color barInk: dark ? "#e3e3dc" : "#1a1c18"

    function px(value: real): real {
        return Math.max(1, Math.round(value * scaleFactor));
    }

    Timer {
        interval: 1000
        running: preview.visible
        repeat: true
        onTriggered: preview.now = new Date()
    }

    RoundedClip {
        anchors.fill: parent
        radius: preview.radius

        Rectangle {
            anchors.fill: parent
            color: M3.surfaceContainerHigh
        }
        Loader {
            id: sceneLoader
            anchors.fill: parent
            active: preview.scene.toString().length > 0
            source: preview.scene
            onLoaded: item.intro = 1
        }
        Binding {
            target: sceneLoader.item
            property: "phase"
            value: preview.phase
            when: sceneLoader.status === Loader.Ready
        }
        Image {
            anchors.fill: parent
            visible: preview.scene.toString().length === 0
            source: preview.image
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
        }

        Row {
            x: preview.px(18)
            height: preview.px(36)
            spacing: preview.px(6)

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: preview.now.toLocaleTimeString(Qt.locale(), Qt.locale().name === "C" ? "HH:mm" : Locale.ShortFormat)
                color: "white"
                font.family: M3.typeface
                font.pixelSize: preview.px(14)
                font.weight: Font.DemiBold
                renderType: Text.QtRendering
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: preview.now.toLocaleDateString(Qt.locale(), "ddd, d MMM")
                color: "white"
                font.family: M3.typeface
                font.pixelSize: preview.px(14)
                font.weight: Font.DemiBold
                renderType: Text.QtRendering
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: preview.px(18)
            height: preview.px(36)
            spacing: preview.px(10)

            Repeater {
                model: ["notifications-disabled", "dnd", "network-wired"]
                delegate: MIcon {
                    required property string modelData
                    anchors.verticalCenter: parent.verticalCenter
                    size: preview.px(16)
                    source: modelData
                    color: "white"
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: preview.px(60)
            color: preview.bar

            Rectangle {
                x: preview.px(12)
                anchors.verticalCenter: parent.verticalCenter
                width: preview.px(76)
                height: preview.px(42)
                radius: height / 2
                color: M3.withAlpha(preview.barInk, 0.08)

                MIcon {
                    anchors.centerIn: parent
                    size: preview.px(22)
                    source: "start-here-kernora"
                    color: preview.barInk
                }
            }

            Row {
                anchors.centerIn: parent
                spacing: preview.px(30)

                Repeater {
                    model: ["librewolf", "org.kernora.files", "org.kernora.store", "org.kernora.settings"]
                    delegate: Item {
                        id: dockIcon

                        required property string modelData

                        anchors.verticalCenter: parent.verticalCenter
                        width: preview.px(34)
                        height: preview.px(34)

                        AppIcon {
                            anchors.fill: parent
                            visible: preview.iconStyle.length === 0
                            size: dockIcon.width
                            name: dockIcon.modelData
                        }
                        StyledIcon {
                            anchors.fill: parent
                            visible: preview.iconStyle.length > 0
                            size: dockIcon.width
                            names: visible ? [dockIcon.modelData] : []
                            iconStyle: preview.iconStyle
                            shape: preview.iconShape
                        }
                    }
                }
            }
        }
    }
}
