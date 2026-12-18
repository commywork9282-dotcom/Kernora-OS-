/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtCore
import QtQuick
import org.kde.bluezqt as BluezQt
import org.kde.plasma.private.volume as PA
import org.kernora.bartint

Item {
    id: root

    visible: false

    property bool wakeAllowed: false
    property bool autoOn: true

    readonly property bool available: BluezQt.Manager.bluetoothBlocked || BluezQt.Manager.adapters.length > 0
    readonly property bool on: BluezQt.Manager.bluetoothOperational

    readonly property string subtitle: {
        if (!available) {
            return i18n("Unavailable");
        }
        if (!on) {
            return i18n("Off");
        }
        const devices = BluezQt.Manager.connectedDevices;
        if (devices.length === 1) {
            return devices[0].name;
        }
        if (devices.length > 1) {
            return i18np("%1 device", "%1 devices", devices.length);
        }
        return i18n("On");
    }

    readonly property var connected: on ? BluezQt.Manager.connectedDevices : []
    property var pending: ({})
    property var fresh: ({})
    property var recent: []
    property bool enabling: false
    property bool disabling: false
    readonly property bool shownOn: enabling || (on && !disabling)
    readonly property bool connecting: on && connected.length === 0 && Object.values(pending).some(kind => kind === "connect")
    readonly property bool waiting: enabling || disabling || connecting
    readonly property string device: shownOn && connected.length === 1 ? connected[0].name : ""
    readonly property string phase: !shownOn ? "off" : connected.length > 0 ? "on" : waiting ? "search" : "disconnected"
    readonly property string status: {
        if (connecting) {
            return i18nc("Bluetooth tile while a device connects", "Connecting...");
        }
        if (enabling) {
            return i18nc("Bluetooth tile while Bluetooth turns on", "Turning on…");
        }
        if (!shownOn || connected.length === 0) {
            return "";
        }
        if (connected.length > 1) {
            return i18np("%1 device", "%1 devices", connected.length);
        }
        const first = connected[0];
        if (first.battery) {
            return i18n("%1% battery", first.battery.percentage);
        }
        const offers = service => Array.from(first.uuids).some(uuid => uuid.toLowerCase().startsWith("0000" + service + "-"));
        if (offers("fdf0") || offers("1854")) {
            return i18nc("kind of Bluetooth device", "Hearing aids");
        }
        const kind = first.deviceClass;
        const minor = kind & 0x1ffc;
        const renders = (kind & 0xffe000 & 0x040000) !== 0;
        if (renders || [0x0414, 0x0418, 0x0420, 0x0428, 0x044c].includes(minor)) {
            return i18nc("kind of Bluetooth device", "Audio");
        }
        if ([0x0404, 0x0408, 0x0420].includes(minor)) {
            return i18nc("kind of Bluetooth device", "Headset");
        }
        if ((kind & 0x1f00) === 0x0500) {
            return i18nc("kind of Bluetooth device", "Input");
        }
        return "";
    }

    function setPending(address: string, kind: string): void {
        const next = Object.assign({}, pending);
        if (kind.length > 0) {
            next[address] = kind;
        } else {
            delete next[address];
        }
        pending = next;
    }

    function key(device: var): string {
        return device.address.toLowerCase().replace(/:/g, "_");
    }

    function claim(sink: QtObject): void {
        for (const address of Object.keys(fresh)) {
            if (sink.name.includes(address)) {
                delete fresh[address];
                ShadeState.muffle();
                sink.choose();
                return;
            }
        }
    }

    function heardConnection(device: var): void {
        if (!device.connected) {
            delete fresh[key(device)];
            return;
        }
        fresh[key(device)] = true;
        recent = [device.address].concat(recent.filter(address => address !== device.address));
        store.setValue("recent", recent.join(","));
        for (let i = 0; i < sinks.count; i++) {
            const sink = sinks.objectAt(i);
            if (sink) {
                claim(sink);
            }
        }
    }

    Instantiator {
        model: BluezQt.Manager.devices
        delegate: Connections {
            required property var modelData
            target: modelData
            function onConnectedChanged(): void {
                root.heardConnection(modelData);
            }
        }
    }
    Instantiator {
        id: sinks
        model: PA.SinkModel {}
        delegate: QtObject {
            required property var model
            readonly property string name: String(model.Name || "").toLowerCase()
            function choose(): void {
                model.PulseObject.default = true;
            }
            Component.onCompleted: root.claim(this)
        }
    }

    function connectDevice(device: var): void {
        const address = device.address;
        setPending(address, device.connected ? "disconnect" : "connect");
        const call = device.connected ? device.disconnectFromDevice() : device.connectToDevice();
        if (call && call.finished) {
            call.finished.connect(() => setPending(address, ""));
        } else {
            setPending(address, "");
        }
    }

    function tomorrow(): double {
        const date = new Date();
        date.setDate(date.getDate() + 1);
        date.setHours(5, 0, 0, 0);
        return date.getTime();
    }

    function plan(): void {
        store.setValue("turnOnAt", wakeAllowed && autoOn && available && !on ? String(tomorrow()) : "0");
    }

    function setAutoOn(enable: bool): void {
        autoOn = enable;
        store.setValue("autoOn", enable);
        plan();
    }

    onOnChanged: {
        enabling = false;
        disabling = false;
        settleTimer.stop();
        if (on || available) {
            plan();
        }
    }

    Timer {
        id: settleTimer
        interval: 8000
        onTriggered: {
            root.enabling = false;
            root.disabling = false;
        }
    }

    Component.onCompleted: {
        autoOn = String(store.value("autoOn", "true")) === "true";
        recent = String(store.value("recent", "")).split(",").filter(address => address.length > 0);
    }

    Settings {
        id: store
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernora-quicksettingsrc"
        category: "Bluetooth"
    }

    Timer {
        interval: 60000
        repeat: true
        triggeredOnStart: true
        running: root.wakeAllowed && root.autoOn && root.available && !root.on
        onTriggered: {
            const at = Number(store.value("turnOnAt", "0"));
            if (at > 0 && Date.now() >= at) {
                root.setPower(true);
            }
        }
    }

    function toggle(): void {
        const enable = !shownOn;
        enabling = enable && !on;
        disabling = !enable && on;
        if (enabling || disabling) {
            settleTimer.restart();
        }
        setPower(enable);
    }

    function setPower(enable: bool): void {
        BluezQt.Manager.bluetoothBlocked = !enable;
        BluezQt.Manager.adapters.forEach(adapter => {
            adapter.powered = enable;
        });
    }
}
