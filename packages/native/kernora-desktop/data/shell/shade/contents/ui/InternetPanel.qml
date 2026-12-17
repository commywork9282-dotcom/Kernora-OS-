/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import "m3"
import "sources" as Sources

ColumnLayout {
    id: panel

    required property QtObject backend
    signal back()
    signal requestClose()

    spacing: 12

    property string asking: ""

    Sources.NetworkList {
        id: networks
        active: panel.visible
    }

    function activate(row: var): void {
        if (networks.connected(row) || networks.connecting(row)) {
            networks.leave(row);
        } else if (networks.needsPassword(row)) {
            panel.asking = row.name;
        } else {
            networks.join(row);
        }
    }

    PanelHeader {
        Layout.fillWidth: true
        title: i18n("Internet")
        switchVisible: networks.wifiAvailable && !networks.airplane
        switchChecked: networks.wifiOn
        onBack: panel.back()
        onSwitched: checked => networks.enable(checked)
    }

    MText {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        visible: networks.airplane
        role: "bodyMedium"
        color: M3.surfaceVariantContent
        wrapMode: Text.Wrap
        text: i18n("Airplane mode is on. Wi-Fi stays off until you turn it off.")
    }

    PanelGroup {
        Layout.fillWidth: true
        visible: networks.wired.length > 0

        Repeater {
            model: networks.wired
            delegate: PanelRow {
                required property var modelData
                width: parent.width
                icon: "network-wired"
                title: i18n("Ethernet")
                subtitle: networks.stateText(modelData)
                active: networks.connected(modelData)
            }
        }
    }

    PanelGroup {
        Layout.fillWidth: true
        visible: networks.wifiAvailable && networks.wifiOn && !networks.airplane

        MText {
            visible: networks.wireless.length === 0
            width: parent.width
            topPadding: 12
            bottomPadding: 12
            horizontalAlignment: Text.AlignHCenter
            role: "bodyMedium"
            color: M3.surfaceVariantContent
            text: i18n("Looking for networks…")
        }

        Repeater {
            model: networks.wireless
            delegate: Column {
                id: entry
                required property var modelData
                width: parent.width

                PanelRow {
                    width: parent.width
                    icon: entry.modelData.icon
                    title: entry.modelData.name
                    subtitle: networks.stateText(entry.modelData)
                    active: networks.connected(entry.modelData)
                    busy: networks.connecting(entry.modelData)
                    trailingIcon: networks.secured(entry.modelData) ? "object-locked" : ""
                    onClicked: panel.activate(entry.modelData)
                }

                RowLayout {
                    visible: panel.asking === entry.modelData.name
                    width: parent.width
                    spacing: 8

                    QQC2.TextField {
                        id: password
                        Layout.fillWidth: true
                        Layout.leftMargin: 12
                        echoMode: TextInput.Password
                        placeholderText: i18n("Password")
                        onVisibleChanged: if (visible) { text = ""; forceActiveFocus(); }
                        onAccepted: connectButton.clicked()
                    }
                    MButton {
                        id: connectButton
                        Layout.rightMargin: 4
                        variant: "filled"
                        text: i18n("Connect")
                        enabled: networks.passwordFits(entry.modelData, password.text)
                        onClicked: {
                            networks.joinWith(entry.modelData, password.text);
                            panel.asking = "";
                        }
                    }
                }
            }
        }
    }

    MButton {
        Layout.alignment: Qt.AlignRight
        variant: "tonal"
        icon: "configure"
        text: i18n("Network settings")
        onClicked: {
            panel.backend.openSettings("network");
            panel.requestClose();
        }
    }
}
