/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.kernora.m3

FocusScope {
    id: view

    property var item: null
    property real phase: 0.35
    property var clock: null
    property bool lockChecked: true
    property bool homeChecked: true
    property bool busy: false

    signal apply()
    signal cancel()

    readonly property bool live: !!(item && item.scene)
    readonly property real aspect: Screen.width / Math.max(1, Screen.height)

    Keys.onEscapePressed: if (!busy) cancel()

    component LabelCheckbox: Item {
        id: box

        property bool checked: false
        property string text

        signal toggled()

        width: 48 + label.implicitWidth
        height: 48
        activeFocusOnTab: true
        Accessible.role: Accessible.CheckBox
        Accessible.name: text
        Accessible.checked: checked
        Keys.onSpacePressed: toggled()
        Keys.onReturnPressed: toggled()

        Rectangle {
            x: 14
            y: 14
            width: 20
            height: 20
            radius: 10
            color: box.checked ? M3.primary : "transparent"
            border.width: box.checked ? 0 : 2
            border.color: M3.primary

            MIcon {
                anchors.centerIn: parent
                size: 16
                visible: box.checked
                source: "checkmark"
                color: M3.primaryContent
            }
        }
        Rectangle {
            x: 4
            y: 4
            width: 40
            height: 40
            radius: 20
            color: M3.primary
            opacity: boxMouse.pressed ? 0.1 : boxMouse.containsMouse || box.activeFocus ? 0.08 : 0
        }
        MText {
            id: label
            x: 48
            anchors.verticalCenter: parent.verticalCenter
            role: "bodyLarge"
            font.pixelSize: 16
            color: M3.surfaceContent
            text: box.text
        }
        MouseArea {
            id: boxMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: box.toggled()
        }
    }

    MText {
        id: title
        x: 24
        y: 24
        width: parent.width - 48
        horizontalAlignment: Text.AlignHCenter
        role: "displaySmall"
        font.pixelSize: 36
        lineHeight: 44
        lineHeightMode: Text.FixedHeight
        color: M3.surfaceContent
        wrapMode: Text.Wrap
        text: i18n("Apply wallpaper?")
    }

    Item {
        id: area

        readonly property real half: (width - 8) / 2
        readonly property real previewHeight: Math.max(1, Math.min(height - 8 - 48, half / view.aspect))
        readonly property real previewWidth: previewHeight * view.aspect

        anchors.top: title.bottom
        anchors.topMargin: 24
        anchors.bottom: buttons.top
        anchors.bottomMargin: 16
        x: 16
        width: parent.width - 32

        Column {
            x: area.half - width
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            LockPreview {
                width: area.previewWidth
                height: area.previewHeight
                radius: Math.min(width, height) * 0.1
                image: view.item && !view.live ? view.item.image || "" : ""
                scene: view.live ? view.item.scene : ""
                phase: view.phase
                clock: view.clock
            }
            LabelCheckbox {
                anchors.horizontalCenter: parent.horizontalCenter
                text: i18n("Lock screen")
                checked: view.lockChecked
                onToggled: view.lockChecked = !view.lockChecked
            }
        }

        Column {
            x: area.half + 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            HomePreview {
                width: area.previewWidth
                height: area.previewHeight
                radius: Math.min(width, height) * 0.1
                image: view.item && !view.live ? view.item.image || "" : ""
                scene: view.live ? view.item.scene : ""
                phase: view.phase
            }
            LabelCheckbox {
                anchors.horizontalCenter: parent.horizontalCenter
                text: i18n("Home screen")
                checked: view.homeChecked
                onToggled: view.homeChecked = !view.homeChecked
            }
        }
    }

    Item {
        id: buttons
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8 + 24
        x: 24
        width: parent.width - 48
        height: 56

        BigButton {
            anchors.right: parent.horizontalCenter
            anchors.rightMargin: 4
            width: Math.min(Math.max(178, implicitWidth), (buttons.width - 8) / 2)
            height: 56
            filled: false
            text: i18n("Cancel")
            enabled: !view.busy
            onClicked: view.cancel()
        }
        BigButton {
            anchors.left: parent.horizontalCenter
            anchors.leftMargin: 4
            width: Math.min(Math.max(178, implicitWidth), (buttons.width - 8) / 2)
            height: 56
            text: i18n("Apply")
            enabled: (view.lockChecked || view.homeChecked) && !view.busy
            onClicked: view.apply()
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: view.busy
        color: M3.withAlpha(M3.scrim, 0.32)

        MouseArea {
            anchors.fill: parent
        }

        Rectangle {
            anchors.centerIn: parent
            width: progressRow.implicitWidth + 48
            height: progressRow.implicitHeight + 48
            radius: 28
            color: M3.surface

            Row {
                id: progressRow
                anchors.centerIn: parent
                spacing: 16

                MCircularProgress {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 32
                    height: 32
                    running: view.busy
                }
                MText {
                    anchors.verticalCenter: parent.verticalCenter
                    role: "bodyLarge"
                    color: M3.surfaceContent
                    text: i18n("Setting wallpaper…")
                }
            }
        }
    }
}
