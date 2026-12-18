/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import "m3"
import "sources" as Sources

ColumnLayout {
    id: panel

    required property QtObject backend
    signal back()
    signal requestClose()

    spacing: 12

    readonly property Sources.BluetoothList list: Sources.BluetoothList {
        shared: panel.backend.bluetooth ?? null
    }

    function status(device: var): string {
        if (panel.list.busy(device)) {
            return device.connected ? i18n("Disconnecting…") : i18n("Connecting…");
        }
        const parts = [device.connected ? i18n("Connected") : i18n("Not connected")];
        if (device.battery) {
            parts.push(i18n("%1% battery", device.battery.percentage));
        }
        return parts.join(" · ");
    }

    PanelHeader {
        Layout.fillWidth: true
        title: i18n("Bluetooth")
        switchVisible: panel.list.available
        switchChecked: panel.list.on
        onBack: panel.back()
        onSwitched: checked => panel.list.setPower(checked)
    }

    MText {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        visible: !panel.list.available || !panel.list.on
        role: "bodyMedium"
        color: M3.surfaceVariantContent
        wrapMode: Text.Wrap
        text: !panel.list.available ? i18n("This computer has no Bluetooth.") : i18n("Turn Bluetooth on to use your devices.")
    }

    PanelGroup {
        Layout.fillWidth: true
        visible: panel.list.available && panel.list.on

        MText {
            visible: panel.list.paired.length === 0
            width: parent.width
            topPadding: 12
            bottomPadding: 12
            horizontalAlignment: Text.AlignHCenter
            role: "bodyMedium"
            color: M3.surfaceVariantContent
            text: i18n("No paired devices yet.")
        }

        Repeater {
            model: panel.list.paired
            delegate: PanelRow {
                required property var modelData
                width: parent.width
                icon: panel.list.icon(modelData)
                title: modelData.name
                subtitle: panel.status(modelData)
                active: modelData.connected
                busy: panel.list.busy(modelData)
                onClicked: panel.list.toggle(modelData)
            }
        }
    }

    MButton {
        Layout.alignment: Qt.AlignRight
        visible: panel.list.available
        variant: "tonal"
        icon: "list-add"
        text: i18n("Pair new device")
        onClicked: {
            panel.backend.openSettings("bluetooth");
            panel.requestClose();
        }
    }
}
