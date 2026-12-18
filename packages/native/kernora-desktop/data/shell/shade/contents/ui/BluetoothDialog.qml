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

    readonly property Sources.BluetoothList list: Sources.BluetoothList {
        shared: page.backend.bluetooth ?? null
    }
    readonly property string changes: list.paired.map(device => device.address + list.rank(device) + list.busy(device)).join() + list.on
    property bool opened: false
    property bool switching: false
    property bool wanted: false

    function openSettings(): void {
        backend.openSettings("bluetooth");
        requestClose();
    }

    function setPower(enable: bool): void {
        if (switching || enable === list.on) {
            return;
        }
        wanted = enable;
        switching = true;
        giveUp.restart();
        list.setPower(enable);
    }

    function status(device: var): string {
        if (list.busy(device)) {
            return list.pending[device.address] === "disconnect" ? i18n("Disconnecting…") : i18n("Connecting…");
        }
        if (!device.connected) {
            return i18nc("a known Bluetooth device", "Saved");
        }
        const charge = device.battery ? device.battery.percentage : -1;
        if (list.playing(device)) {
            return charge < 0 ? i18nc("a Bluetooth device that plays sound", "Active") : i18n("Active. %1% battery.", charge);
        }
        return charge < 0 ? i18n("Connected") : i18nc("charge of a connected Bluetooth device", "%1% battery", charge);
    }

    title: i18n("Bluetooth")
    subtitle: list.on ? i18n("Tap to connect or disconnect a device") : i18n("Bluetooth is off")
    subtitleColor: M3.surfaceContent
    progress: "busy"
    progressRunning: switching || settle.running
    bodyMargin: 16
    bodyMinimum: 145 - foot
    subtitleShift: 10.5
    footGap: 9

    onChangesChanged: {
        if (opened) {
            settle.restart();
        }
    }
    Component.onCompleted: opened = true

    Connections {
        target: page.list
        function onOnChanged(): void {
            page.switching = false;
        }
    }
    Timer {
        id: settle
        interval: 1500
    }
    Timer {
        id: giveUp
        interval: 8000
        onTriggered: page.switching = false
    }

    DialogRow {
        width: parent.width
        implicitHeight: 68
        titleRole: "brandBodyLarge"
        title: i18n("Use Bluetooth")
        clickable: false

        DialogSwitch {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            width: 55.6
            text: i18n("Use Bluetooth")
            checked: page.switching ? page.wanted : page.list.on
            enabled: !page.switching
            onToggled: {
                page.setPower(checked);
                checked = Qt.binding(() => page.switching ? page.wanted : page.list.on);
            }
        }
    }

    Column {
        width: parent.width
        visible: page.list.on

        Repeater {
            model: page.list.on ? page.list.paired.slice(0, 3) : []

            delegate: Item {
                id: slot
                required property var modelData
                width: parent.width
                height: 76

                DialogRow {
                    width: parent.width
                    active: page.list.playing(slot.modelData)
                    waiting: page.list.busy(slot.modelData)
                    iconSize: 36
                    iconGap: 20
                    iconInset: 6
                    iconFill: page.list.iconBacks[page.list.hue(slot.modelData)]
                    iconColor: Qt.tint(iconFill, page.list.iconInks[page.list.hue(slot.modelData)])
                    supporting: content
                    icon: page.list.icon(slot.modelData)
                    title: slot.modelData.name
                    subtitle: page.status(slot.modelData)
                    actionIcon: "kernora-platform-settings"
                    actionText: i18n("Bluetooth settings")
                    onClicked: page.list.press(slot.modelData)
                    onActionClicked: page.openSettings()
                }
            }
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            visible: page.list.paired.length > 3
            startPadding: 26
            iconGap: 26
            icon: "kernora-platform-more"
            title: i18nc("all Bluetooth devices", "See all")
            onClicked: page.openSettings()
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            startPadding: 26
            iconGap: 26
            icon: "kernora-platform-add"
            title: i18n("Pair new device")
            onClicked: page.openSettings()
        }
    }

    Column {
        width: parent.width
        visible: !page.list.on

        DialogRow {
            width: parent.width
            implicitHeight: 68
            titleRole: "brandBodyLarge"
            title: i18n("Automatically turn on tomorrow")
            clickable: false

            DialogSwitch {
                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                width: 55.6
                text: i18n("Automatically turn on tomorrow")
                checked: page.backend.btAutoOn
                onToggled: {
                    page.backend.setBluetoothAutoOn(checked);
                    checked = Qt.binding(() => page.backend.btAutoOn);
                }
            }
        }
        Item {
            width: 1
            height: 20
        }
        MIcon {
            x: 20
            size: 24
            source: "kernora-platform-info"
            color: M3.outline
        }
        Item {
            width: 1
            height: 20
        }
        MText {
            x: 20
            width: parent.width - 44
            role: "brandBodyMedium"
            wrapMode: Text.Wrap
            maximumLineCount: 4
            text: page.backend.btAutoOn ? i18n("Bluetooth will turn on tomorrow morning") : i18n("Features like Quick Share use Bluetooth")
        }
    }
}
