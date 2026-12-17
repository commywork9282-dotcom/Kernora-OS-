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

    property string mode: "list"
    property var asked: null
    property bool sharing: false
    property string sharedName: ""
    property string sharedPassword: ""
    property string sharedCode: ""

    cover: sharing ? sharePage : null

    readonly property var current: networks.wireless.find(row => networks.connected(row)) ?? null
    readonly property var cable: networks.wired.find(row => networks.connected(row)) ?? null
    readonly property bool wifi: networks.wifiAvailable && networks.wifiOn
    readonly property int room: 3 - (current ? 1 : 0)
    readonly property var others: wifi ? networks.wireless.filter(row => row !== current) : []

    function openSettings(): void {
        backend.openSettings("network");
        requestClose();
    }

    function pick(row: var): void {
        if (networks.connecting(row)) {
            networks.leave(row);
        } else if (networks.needsPassword(row)) {
            asked = row;
            password.text = "";
            reveal.checked = false;
            mode = "password";
            password.focusInput();
        } else {
            networks.join(row);
        }
    }

    function submit(): void {
        if (asked && networks.passwordFits(asked, password.text)) {
            networks.joinWith(asked, password.text);
            mode = "list";
        }
    }

    Sources.NetworkList {
        id: networks
        onCodeReady: (name, password, code) => {
            page.sharedName = name;
            page.sharedPassword = password;
            page.sharedCode = code;
            page.sharing = true;
        }
    }

    Component {
        id: sharePage

        WifiSharePage {
            network: page.sharedName
            password: page.sharedPassword
            content: page.sharedCode
            onBackRequested: page.sharing = false
            onFileShared: path => {
                page.backend.shareFile(path);
                page.requestClose();
            }
        }
    }

    goBack: () => {
        if (sharing) {
            sharing = false;
            return true;
        }
        if (mode === "list") {
            return false;
        }
        mode = "list";
        return true;
    }

    title: mode === "password" ? (asked ? asked.name : "") : networks.airplane ? i18n("Airplane mode") : i18n("Internet")
    subtitle: {
        if (mode === "password") {
            return "";
        }
        if (!networks.wifiAvailable) {
            return cable ? "" : i18n("No networks available");
        }
        if (!networks.wifiOn) {
            return i18n("Wi-Fi is off");
        }
        if (others.length > 0) {
            return i18n("Tap a network to connect");
        }
        return networks.scanning ? i18n("Searching for networks…") : current ? i18n("No other networks available") : i18n("No networks available");
    }
    progress: mode === "list" ? "scan" : ""
    progressRunning: wifi && networks.scanning

    neutralText: mode === "password" ? i18n("Cancel")
        : networks.airplane ? i18n("Turn off airplane mode")
        : current && networks.canShare(current) ? i18n("Share Wi‑Fi") : ""
    onNeutralClicked: {
        if (mode === "password") {
            mode = "list";
        } else if (networks.airplane) {
            networks.leaveAirplane();
        } else if (current) {
            networks.share(current);
        }
    }
    confirmText: mode === "password" ? i18n("Connect") : i18n("Done")
    confirmEnabled: mode !== "password" || (asked !== null && networks.passwordFits(asked, password.text))
    confirmCloses: mode === "list"
    onConfirmed: {
        if (mode === "password") {
            submit();
        }
    }

    Column {
        width: parent.width
        visible: page.mode === "list"

        DialogRow {
            width: parent.width
            visible: page.cable !== null
            active: true
            lines: 2
            startPadding: 22
            endPadding: 22
            textEnd: 7
            titleRole: "brandBodyLarge"
            icon: "kernora-platform-ethernet"
            title: i18n("Ethernet")
            subtitle: networks.wifiAvailable ? i18n("To switch networks, disconnect ethernet") : i18n("Connected")
            onClicked: page.openSettings()
        }
        DialogRow {
            width: parent.width
            visible: networks.wifiAvailable
            titleRole: "brandBodyLarge"
            title: i18n("Wi-Fi")
            startPadding: 22
            clickable: false

            DialogSwitch {
                anchors.right: parent.right
                anchors.rightMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                text: i18n("Wi-Fi")
                checked: networks.wifiOn
                onToggled: {
                    networks.enable(checked);
                    checked = Qt.binding(() => networks.wifiOn);
                }
            }
        }
        DialogRow {
            width: parent.width
            visible: page.wifi && page.current !== null
            active: true
            wifiLevel: page.current ? networks.level(page.current) : 0
            wifiError: page.backend.network !== null && page.backend.network.wifiLimited
            title: page.current ? page.current.name : ""
            subtitle: i18n("Connected")
            mark: "kernora-platform-settings"
            onClicked: page.openSettings()
        }
        Repeater {
            model: page.others.slice(0, page.room)

            delegate: DialogRow {
                required property var modelData
                width: parent.width
                lines: 2
                wifiLevel: networks.level(modelData)
                iconColor: M3.outline
                markColor: M3.surfaceVariantContent
                title: modelData.name
                subtitle: networks.connecting(modelData) ? i18n("Connecting…")
                    : networks.refused[modelData.ssid] ? i18n("Check password and try again")
                    : modelData.uuid.length > 0 ? i18n("Saved") : ""
                mark: networks.secured(modelData) ? "kernora-platform-lock" : ""
                busy: networks.connecting(modelData)
                onClicked: page.pick(modelData)
            }
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            visible: page.others.length > page.room
            icon: "kernora-platform-more"
            title: i18n("See all")
            onClicked: page.openSettings()
        }
    }

    Column {
        width: parent.width
        visible: page.mode === "password"
        spacing: 8

        DialogField {
            id: password
            x: 8
            width: parent.width - 16
            label: i18n("Password")
            hidden: !reveal.checked
            onAccepted: page.submit()
        }
        Item {
            id: reveal
            property bool checked: false
            x: 8
            width: parent.width - 16
            height: 48
            activeFocusOnTab: true
            Accessible.role: Accessible.CheckBox
            Accessible.name: i18n("Show password")
            Accessible.checked: checked
            Keys.onSpacePressed: checked = !checked

            MCheckBox {
                id: box
                anchors.verticalCenter: parent.verticalCenter
                checked: reveal.checked
                hovered: revealMouse.containsMouse
                pressed: revealMouse.pressed
                focused: reveal.activeFocus
            }
            MText {
                anchors.left: box.right
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                role: "brandBodyMedium"
                text: i18n("Show password")
            }
            MouseArea {
                id: revealMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: reveal.checked = !reveal.checked
            }
        }
    }
}
