/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.networkmanagement as PlasmaNM

Item {
    id: source

    property bool active: true
    property int limit: 12
    property var wireless: []
    property var wired: []
    property bool scanning: false
    property string joining: ""
    property double joinedAt: 0
    property var refused: ({})

    readonly property bool wifiAvailable: devices.wirelessDeviceAvailable && enabled.wirelessHwEnabled
    readonly property bool wifiOn: enabled.wirelessEnabled
    readonly property bool airplane: PlasmaNM.Configuration.airplaneModeEnabled

    signal codeReady(string name, string password, string code)

    visible: false

    PlasmaNM.EnabledConnections { id: enabled }
    PlasmaNM.AvailableDevices { id: devices }
    PlasmaNM.Handler {
        id: handler
        onWifiCodeReceived: (data, ssid) => source.receive(data, ssid)
    }
    PlasmaNM.NetworkModel { id: networkModel }
    PlasmaNM.AppletProxyModel {
        id: connections
        sourceModel: networkModel
    }

    function scan(): void {
        handler.requestScan("");
        scanning = true;
        scanned.restart();
    }

    onWifiOnChanged: if (active && wifiOn) scan()

    Timer {
        id: scanned
        interval: 3000
        onTriggered: source.scanning = false
    }
    Timer {
        interval: 10000
        repeat: true
        running: source.active && enabled.wirelessEnabled
        triggeredOnStart: true
        onTriggered: source.scan()
    }

    Instantiator {
        id: rows
        model: connections
        delegate: QtObject {
            required property var model
            readonly property int type: model.Type
            readonly property string name: model.ItemUniqueName
            readonly property string ssid: model.Ssid
            readonly property int state: model.ConnectionState
            readonly property string uuid: model.Uuid
            readonly property string connectionPath: model.ConnectionPath
            readonly property string devicePath: model.DevicePath
            readonly property string specificPath: model.SpecificPath
            readonly property int signal: model.Signal
            readonly property int securityType: model.SecurityType
            readonly property string icon: model.ConnectionIcon
            readonly property string deviceState: model.DeviceState ?? ""
            onDeviceStateChanged: source.watch(this)
        }
        onObjectAdded: rebuild.restart()
        onObjectRemoved: rebuild.restart()
    }
    Connections {
        target: connections
        function onDataChanged() { rebuild.restart(); }
        function onLayoutChanged() { rebuild.restart(); }
    }
    Timer {
        id: rebuild
        interval: 150
        onTriggered: {
            const wireless = [], wired = [];
            for (let i = 0; i < rows.count; ++i) {
                const row = rows.objectAt(i);
                if (!row) {
                    continue;
                }
                if (row.type === PlasmaNM.Enums.Wireless) {
                    wireless.push(row);
                } else if (row.type === PlasmaNM.Enums.Wired && row.uuid.length > 0) {
                    wired.push(row);
                }
            }
            const rank = row => row.state === PlasmaNM.Enums.Activated ? 0 : row.state === PlasmaNM.Enums.Activating ? 1 : row.uuid.length > 0 ? 2 : 3;
            wireless.sort((a, b) => rank(a) - rank(b) || b.signal - a.signal);
            wired.sort((a, b) => rank(a) - rank(b));
            const near = wireless.slice(0, source.limit);
            const cables = wired.filter(row => row.state !== PlasmaNM.Enums.Deactivated || wired.length === 1);
            if (!source.same(source.wireless, near)) {
                source.wireless = near;
            }
            if (!source.same(source.wired, cables)) {
                source.wired = cables;
            }
        }
    }

    readonly property string needAuth: i18ndc("plasmanetworkmanagement-libs", "description of waiting for authentication network interface state", "Waiting for authorization")

    function level(row: var): int {
        return row.signal >= 90 ? 4 : row.signal >= 68 ? 3 : row.signal >= 46 ? 2 : row.signal >= 24 ? 1 : 0;
    }

    function watch(row: var): void {
        if (joining.length === 0 || row.ssid !== joining || row.uuid.length === 0) {
            return;
        }
        if (row.state === PlasmaNM.Enums.Activated) {
            joining = "";
        } else if (row.deviceState === needAuth && Date.now() - joinedAt > 1500) {
            refuse(row);
        } else if (row.deviceState === needAuth) {
            stuck.restart();
        }
    }

    Timer {
        id: stuck
        interval: 2500
        onTriggered: {
            const row = source.wireless.find(row => row.ssid === source.joining && row.uuid.length > 0);
            if (row && row.deviceState === source.needAuth) {
                source.refuse(row);
            }
        }
    }

    function refuse(row: var): void {
        const path = row.connectionPath;
        refused = Object.assign({}, refused, {[joining]: true});
        joining = "";
        handler.removeConnection(path);
    }

    function same(a: var, b: var): bool {
        return a.length === b.length && a.every((row, index) => row === b[index]);
    }

    function canShare(row: var): bool {
        return [PlasmaNM.Enums.NoneSecurity, PlasmaNM.Enums.StaticWep, PlasmaNM.Enums.WpaPsk, PlasmaNM.Enums.Wpa2Psk, PlasmaNM.Enums.SAE].includes(row.securityType);
    }

    function share(row: var): void {
        if (row.securityType === PlasmaNM.Enums.NoneSecurity) {
            codeReady(row.ssid, "", wifiCode(row.ssid, "nopass", ""));
        } else if (canShare(row)) {
            handler.requestWifiCode(row.connectionPath, row.ssid, row.securityType);
        }
    }

    function receive(data: string, ssid: string): void {
        const found = /^T:(\w+);P:([^]*);;$/.exec(data.slice(("WIFI:S:" + ssid + ";").length));
        if (found) {
            codeReady(ssid, found[2], wifiCode(ssid, found[1], found[2]));
        }
    }

    function wifiCode(ssid: string, security: string, password: string): string {
        const safe = text => text.replace(/[\\;,:"]/g, "\\$&");
        return "WIFI:S:" + safe(ssid) + ";T:" + security + ";" + (password.length > 0 ? "P:" + safe(password) + ";" : "") + ";";
    }

    function connected(row: var): bool {
        return row.state === PlasmaNM.Enums.Activated;
    }

    function connecting(row: var): bool {
        return row.state === PlasmaNM.Enums.Activating;
    }

    function stateText(row: var): string {
        switch (row.state) {
        case PlasmaNM.Enums.Activated:
            return i18n("Connected");
        case PlasmaNM.Enums.Activating:
            return i18n("Connecting…");
        case PlasmaNM.Enums.Deactivating:
            return i18n("Disconnecting…");
        }
        if (row.type === PlasmaNM.Enums.Wired) {
            return i18n("Cable unplugged");
        }
        if (row.uuid.length > 0) {
            return i18n("Saved");
        }
        if (row.securityType === PlasmaNM.Enums.NoneSecurity) {
            return i18n("Open");
        }
        return secured(row) ? i18n("Secured") : i18n("Available");
    }

    function secured(row: var): bool {
        return row.securityType !== PlasmaNM.Enums.NoneSecurity && row.securityType !== PlasmaNM.Enums.UnknownSecurity;
    }

    function needsPassword(row: var): bool {
        return row.uuid.length === 0
            && [PlasmaNM.Enums.StaticWep, PlasmaNM.Enums.WpaPsk, PlasmaNM.Enums.Wpa2Psk, PlasmaNM.Enums.SAE].includes(row.securityType);
    }

    function passwordFits(row: var, password: string): bool {
        return password.length >= 8 || (row.securityType === PlasmaNM.Enums.StaticWep && password.length >= 5);
    }

    function enable(on: bool): void {
        handler.enableWireless(on);
    }

    function leaveAirplane(): void {
        handler.enableAirplaneMode(false);
        PlasmaNM.Configuration.airplaneModeEnabled = false;
    }

    function join(row: var): void {
        if (row.uuid.length > 0) {
            handler.activateConnection(row.connectionPath, row.devicePath, row.specificPath);
        } else {
            handler.addAndActivateConnection(row.devicePath, row.specificPath);
        }
    }

    function joinWith(row: var, password: string): void {
        joining = row.ssid;
        joinedAt = Date.now();
        refused = Object.assign({}, refused, {[row.ssid]: false});
        handler.addAndActivateConnection(row.devicePath, row.specificPath, password);
    }

    function leave(row: var): void {
        handler.deactivateConnection(row.connectionPath, row.devicePath);
    }
}
