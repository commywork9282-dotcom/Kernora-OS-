/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    title: i18n("Notifications on lock screen")

    ConfigEntry { id: show; file: "kernorarc"; group: "LockNotifications"; key: "show"; defaultValue: "true" }
    ConfigEntry { id: compact; file: "kernorarc"; group: "LockNotifications"; key: "compact"; defaultValue: "false" }
    ConfigEntry { id: seen; file: "kernorarc"; group: "LockNotifications"; key: "seen"; defaultValue: "true" }
    ConfigEntry { id: silent; file: "kernorarc"; group: "LockNotifications"; key: "silent"; defaultValue: "false" }
    ConfigEntry { id: sensitive; file: "kernorarc"; group: "LockNotifications"; key: "sensitive"; defaultValue: "true" }

    function on(entry: var): bool {
        return String(entry.value) === "true";
    }

    readonly property bool shown: on(show)

    HeroSwitch {
        width: parent.width
        title: i18n("Show notifications on lock screen")
        checked: page.shown
        onToggled: checked => show.value = checked ? "true" : "false"
    }

    Row {
        width: parent.width
        spacing: 12
        enabled: page.shown
        opacity: enabled ? 1 : 0.38

        Repeater {
            model: [
                { compact: true, label: i18n("Compact view") },
                { compact: false, label: i18n("Full list") }
            ]

            delegate: Item {
                id: option

                required property var modelData
                readonly property bool selected: page.on(compact) === modelData.compact

                width: (parent.width - 12) / 2
                height: picture.height + 56
                activeFocusOnTab: true

                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.label
                Accessible.checked: selected
                Accessible.onPressAction: pick()
                Keys.onSpacePressed: pick()
                Keys.onReturnPressed: pick()

                function pick(): void {
                    compact.value = modelData.compact ? "true" : "false";
                }

                Rectangle {
                    id: picture
                    width: parent.width
                    height: Math.round(width * 0.5)
                    radius: M3.classic ? M3.cornerCard : 24
                    color: M3.surfaceContainerHigh
                    border.width: option.selected ? 2 : 0
                    border.color: M3.primary
                    clip: true

                    Item {
                        id: screen
                        anchors.fill: parent
                        anchors.margins: 14
                        readonly property real unit: height / 10

                        Column {
                            x: option.modelData.compact ? (screen.width - width) / 2 : (screen.width / 2 - width) / 2
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: screen.unit * 0.5

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "9:30"
                                color: M3.primary
                                font.family: M3.typeface
                                font.pixelSize: screen.unit * 2.8
                                font.weight: Font.Medium
                                renderType: Text.QtRendering
                            }
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: screen.unit * 4.2
                                height: screen.unit * 0.5
                                radius: height / 2
                                color: M3.surfaceVariantContent
                                opacity: 0.6
                            }
                            Row {
                                anchors.horizontalCenter: parent.horizontalCenter
                                spacing: screen.unit * 0.45
                                visible: option.modelData.compact

                                Repeater {
                                    model: 3
                                    delegate: Rectangle {
                                        width: screen.unit * 0.9
                                        height: width
                                        radius: width / 2
                                        color: M3.surfaceContent
                                    }
                                }
                            }
                        }

                        Column {
                            visible: !option.modelData.compact
                            x: screen.width / 2 + screen.unit * 0.4
                            width: screen.width / 2 - screen.unit * 0.4
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            Repeater {
                                model: 3
                                delegate: Rectangle {
                                    id: card
                                    required property int index
                                    width: parent.width
                                    height: screen.unit * 2.1
                                    topLeftRadius: index === 0 ? height / 2.6 : 3
                                    topRightRadius: index === 0 ? height / 2.6 : 3
                                    bottomLeftRadius: index === 2 ? height / 2.6 : 3
                                    bottomRightRadius: index === 2 ? height / 2.6 : 3
                                    color: M3.dark ? M3.surfaceBright : M3.surfaceContainerLowest

                                    Rectangle {
                                        x: screen.unit * 0.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: screen.unit * 1.1
                                        height: width
                                        radius: width / 2
                                        color: [M3.primary, M3.tertiary, M3.secondary][card.index]
                                    }
                                    Column {
                                        x: screen.unit * 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: screen.unit * 0.3

                                        Rectangle {
                                            width: card.width * 0.42
                                            height: screen.unit * 0.42
                                            radius: height / 2
                                            color: M3.surfaceContent
                                        }
                                        Rectangle {
                                            width: card.width * 0.62
                                            height: screen.unit * 0.36
                                            radius: height / 2
                                            color: M3.surfaceVariantContent
                                            opacity: 0.6
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    anchors.top: picture.bottom
                    anchors.topMargin: 8
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 4

                    QQC2.RadioButton {
                        checked: option.selected
                        focusPolicy: Qt.NoFocus
                        onClicked: option.pick()
                        Accessible.ignored: true
                    }
                    Text {
                        text: option.modelData.label
                        color: M3.surfaceContent
                        font.family: M3.typeface
                        font.pixelSize: 16
                        renderType: Text.QtRendering
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: option.pick()
                }
            }
        }
    }

    Group {
        title: i18n("What to show on lock screen")
        enabled: page.shown
        opacity: enabled ? 1 : 0.38

        ListItem {
            title: i18n("Show seen notifications")
            icon: "notifications"
            iconStyle: "plain"
            checkable: true
            checked: page.on(seen)
            onToggled: on => seen.value = on ? "true" : "false"
        }
        ListItem {
            title: i18n("Show silent notifications")
            icon: "notifications-disabled"
            iconStyle: "plain"
            checkable: true
            checked: page.on(silent)
            onToggled: on => silent.value = on ? "true" : "false"
        }
        ListItem {
            title: i18n("Show sensitive content")
            subtitle: i18n("Show message text and other details while the screen is locked")
            icon: "view-visible"
            iconStyle: "plain"
            checkable: true
            checked: page.on(sensitive)
            onToggled: on => sensitive.value = on ? "true" : "false"
        }
    }
}
