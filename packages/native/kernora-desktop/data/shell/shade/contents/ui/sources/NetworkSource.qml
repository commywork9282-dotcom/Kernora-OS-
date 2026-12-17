/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.networkmanagement as PlasmaNM

Item {
    id: root

    PlasmaNM.EnabledConnections {
        id: enabled
    }
    PlasmaNM.AvailableDevices {
        id: devices
    }
    PlasmaNM.NetworkStatus {
        id: status
    }
    PlasmaNM.ConnectionIcon {
        id: connection
    }
    PlasmaNM.Handler {
        id: handler
    }

    NetworkList {
        id: list
        active: false
        onWirelessChanged: root.resumeWifi()
    }
    Timer {
        id: phaseLimit
        interval: 10000
        onTriggered: root.wifiPhase = ""
    }

    Timer {
        id: lookAgain
        interval: 2000
        onTriggered: {
            if (root.wifiOn && !root.wifiRow) {
                list.scan();
            }
        }
    }

    Timer {
        id: forget
        interval: 4000
        onTriggered: {
            root.pausedUuid = "";
            root.resumeWifi();
        }
    }

    property string wifiPhase: ""
    property bool resumed: false
    property string pausedUuid: ""
    readonly property var wifiRow: list.wireless.find(row => list.connected(row)) ?? null
    readonly property bool wifiActive: wifiPhase === "scanning" || (wifiPhase !== "pausing" && wifiOn && wifiRow !== null)
    readonly property string wifiState: {
        if (wifiPhase === "scanning") {
            return i18n("Scanning for Wi‑Fi…");
        }
        if (wifiPhase !== "pausing" && !wifiOn) {
            return "";
        }
        if (wifiActive) {
            return wifiRow.ssid;
        }
        if (airplaneOn) {
            return i18n("Airplane mode");
        }
        return list.wireless.length > 0 ? i18n("Networks available") : i18n("Networks unavailable");
    }

    readonly property int wifiLevel: {
        const signal = wifiRow ? wifiRow.signal : 0;
        return signal >= 90 ? 4 : signal >= 68 ? 3 : signal >= 46 ? 2 : signal >= 24 ? 1 : 0;
    }
    readonly property bool wifiLimited: wifiRow !== null && !wiredConnected && statusIcon.includes("-limited")

    onWifiOnChanged: if (!wifiOn) wifiPhase = ""
    onWifiRowChanged: {
        if (wifiPhase === (wifiRow ? "scanning" : "pausing")) {
            wifiPhase = "";
            phaseLimit.stop();
        }
        if (wifiRow) {
            pausedUuid = "";
        }
    }

    function resumeWifi(): void {
        if (wifiPhase !== "scanning" || resumed || list.wireless.some(row => list.connecting(row))) {
            return;
        }
        const saved = list.wireless.filter(row => row.uuid.length > 0 && row.signal > 0);
        const row = pausedUuid.length > 0 ? saved.find(row => row.uuid === pausedUuid) : saved[0];
        if (row) {
            resumed = true;
            pausedUuid = "";
            list.join(row);
        }
    }

    function scanWifi(): void {
        wifiPhase = "scanning";
        resumed = false;
        phaseLimit.restart();
        list.scan();
        forget.restart();
        resumeWifi();
    }

    function pauseWifi(): void {
        wifiPhase = "pausing";
        phaseLimit.restart();
        const row = wifiRow ?? list.wireless.find(row => list.connecting(row));
        if (row) {
            pausedUuid = row.uuid;
            list.leave(row);
            lookAgain.restart();
        }
    }

    function tapWifi(): void {
        if (wifiPhase === "pausing") {
            scanWifi();
        } else if (wifiPhase === "scanning") {
            pauseWifi();
        } else if (!wifiOn) {
            handler.enableWireless(true);
            scanWifi();
        } else if (wifiRow) {
            pauseWifi();
        } else {
            scanWifi();
        }
    }

    readonly property string statusIcon: connection.connectionIcon
    readonly property bool connecting: connection.connecting

    readonly property bool wifiAvailable: devices.wirelessDeviceAvailable && enabled.wirelessHwEnabled
    readonly property bool wifiOn: enabled.wirelessEnabled
    readonly property bool wifiConnected: statusIcon.startsWith("network-wireless")
        && !statusIcon.includes("disconnected") && !statusIcon.includes("offline")
        && !statusIcon.includes("acquiring")

    readonly property string connectionName: {
        const first = (status.activeConnections || "").split("\n")[0] || "";
        const colon = first.lastIndexOf(":");
        return colon > 0 ? first.slice(0, colon).trim() : first.trim();
    }

    readonly property string wifiSubtitle: {
        if (!wifiAvailable) {
            return i18n("Unavailable");
        }
        if (!wifiOn) {
            return i18n("Off");
        }
        if (connecting) {
            return i18n("Connecting…");
        }
        if (wifiConnected && connectionName.length > 0) {
            return connectionName;
        }
        return i18n("Not connected");
    }

    function toggleWifi(): void {
        handler.enableWireless(!wifiOn);
    }

    readonly property bool wiredConnected: statusIcon.startsWith("network-wired")
        && !statusIcon.includes("disconnected") && !statusIcon.includes("offline")
        && !statusIcon.includes("acquiring")

    readonly property bool internetAvailable: wifiAvailable || devices.wiredDeviceAvailable || wiredConnected
    readonly property bool internetOn: wiredConnected || (wifiAvailable && wifiOn)

    readonly property string internetIcon: {
        if (wiredConnected) {
            return "network-wired-activated";
        }
        if (!wifiAvailable || !wifiOn) {
            return airplaneOn ? "airplane-mode" : "network-wireless-offline";
        }
        return statusIcon.startsWith("network-wireless") ? statusIcon : "network-wireless";
    }

    readonly property string internetSubtitle: {
        if (connecting) {
            return i18n("Connecting…");
        }
        if (wiredConnected) {
            return wifiConnected && connectionName.length > 0 ? connectionName : i18n("Ethernet");
        }
        if (airplaneOn && !wifiOn) {
            return i18n("Airplane mode");
        }
        if (!wifiAvailable) {
            return devices.wiredDeviceAvailable ? i18n("Cable unplugged") : i18n("Unavailable");
        }
        if (!wifiOn) {
            return i18n("Wi-Fi off");
        }
        if (wifiConnected && connectionName.length > 0) {
            return connectionName;
        }
        return i18n("Not connected");
    }

    function toggleInternet(): void {
        if (wifiAvailable && !airplaneOn) {
            toggleWifi();
        }
    }

    readonly property bool airplaneAvailable: devices.wirelessDeviceAvailable || devices.modemDeviceAvailable
    readonly property bool airplaneOn: PlasmaNM.Configuration.airplaneModeEnabled

    function toggleAirplane(): void {
        const enable = !airplaneOn;
        handler.enableAirplaneMode(enable);
        PlasmaNM.Configuration.airplaneModeEnabled = enable;
    }
}
