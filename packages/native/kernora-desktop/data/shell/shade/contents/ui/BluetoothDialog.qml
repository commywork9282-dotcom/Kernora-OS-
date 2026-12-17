/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"
import "sources" as Sources

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    readonly property Sources.BluetoothList list: Sources.BluetoothList {}

    function openSettings(): void {
        backend.openSettings("bluetooth");
        requestClose();
    }

    function status(device: var): string {
        if (list.busy(device)) {
            return device.connected ? i18n("Disconnecting…") : i18n("Connecting…");
        }
        if (!device.connected) {
            return i18n("Saved");
        }
        return device.battery ? i18n("Connected · %1% battery", device.battery.percentage) : i18n("Connected");
    }

    title: i18n("Bluetooth")
    subtitle: list.on ? i18n("Tap to connect or disconnect a device") : i18n("Bluetooth is off")
    progressShown: true
    bodyMargin: 16

    DialogRow {
        width: parent.width
        implicitHeight: 68
        titleRole: "bodyLarge"
        title: i18n("Use Bluetooth")
        onClicked: page.list.setPower(!page.list.on)

        MSwitch {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            text: i18n("Use Bluetooth")
            checked: page.list.on
            onToggled: {
                page.list.setPower(checked);
                checked = Qt.binding(() => page.list.on);
            }
        }
    }

    Column {
        width: parent.width
        visible: page.list.on
        spacing: 4

        Repeater {
            model: page.list.on ? page.list.paired.slice(0, 3) : []

            delegate: DialogRow {
                required property var modelData
                width: parent.width
                active: modelData.connected
                busy: page.list.busy(modelData)
                separated: true
                icon: page.list.icon(modelData)
                title: modelData.name
                subtitle: page.status(modelData)
                actionIcon: "configure"
                actionText: i18n("Bluetooth settings")
                onClicked: page.list.toggle(modelData)
                onActionClicked: page.openSettings()
            }
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            visible: page.list.paired.length > 3
            icon: "go-next"
            title: i18n("See all")
            onClicked: page.openSettings()
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            icon: "list-add"
            title: i18n("Pair new device")
            onClicked: page.openSettings()
        }
    }
}
