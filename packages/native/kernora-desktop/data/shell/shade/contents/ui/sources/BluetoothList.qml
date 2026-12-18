/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQml
import org.kde.bluezqt as BluezQt
import org.kde.plasma.private.volume as PA
import org.kernora.bartint

QtObject {
    id: source

    readonly property var manager: BluezQt.Manager
    readonly property bool available: manager.adapters.length > 0 || manager.bluetoothBlocked
    readonly property bool on: manager.bluetoothOperational
    readonly property var paired: Array.from(manager.devices)
        .filter(device => device.paired)
        .sort((a, b) => (rank(a) - rank(b)) || (recency(a) - recency(b)) || a.name.localeCompare(b.name))
    property QtObject shared: null
    readonly property var pending: shared ? shared.pending : ({})
    readonly property list<color> iconBacks: ["#fad2cf", "#ceead6", "#feefc3", "#fedfc8", "#fdcfe8", "#e9d2fd", "#cbf0f8"]
    readonly property list<color> iconInks: ["#b4a50e0e", "#b40d652d", "#b4e37400", "#b4b06000", "#b49c166b", "#b4681da8", "#b4007b83"]

    readonly property Instantiator outputs: Instantiator {
        model: PA.SinkModel {}
        delegate: QtObject {
            required property var model
            readonly property string name: String(model.Name || "").toLowerCase()
            readonly property bool chosen: model.Default === true
            function choose(): void {
                ShadeState.muffle();
                model.PulseObject.default = true;
            }
        }
    }

    function output(device: var): var {
        if (!device.connected) {
            return null;
        }
        const address = device.address.toLowerCase().replace(/:/g, "_");
        for (let i = 0; i < outputs.count; i++) {
            const item = outputs.objectAt(i);
            if (item && item.name.includes(address)) {
                return item;
            }
        }
        return null;
    }

    function playing(device: var): bool {
        const item = output(device);
        return item !== null && item.chosen;
    }

    function hue(device: var): int {
        let hash = 0;
        for (const letter of String(device.address)) {
            hash = (Math.imul(31, hash) + letter.charCodeAt(0)) | 0;
        }
        return Math.abs(hash % iconBacks.length);
    }

    function recency(device: var): real {
        const at = shared ? shared.recent.indexOf(device.address) : -1;
        return at < 0 ? Number.MAX_SAFE_INTEGER : at;
    }

    function rank(device: var): int {
        if (!device.connected) {
            return 3;
        }
        const item = output(device);
        return item === null ? 2 : item.chosen ? 0 : 1;
    }

    function press(device: var): void {
        const item = output(device);
        if (item !== null && !item.chosen) {
            item.choose();
        } else {
            toggle(device);
        }
    }

    function setPower(enable: bool): void {
        manager.bluetoothBlocked = !enable;
        for (const adapter of Array.from(manager.adapters)) {
            adapter.powered = enable;
        }
    }

    function hidIcon(kind: int): string {
        switch (kind) {
        case 0x540:
        case 0x5c0:
            return "kernora-platform-keyboard";
        case 0x580:
            return "kernora-platform-mouse";
        }
        return "kernora-platform-controller";
    }

    function classOf(device: var): int {
        if (device.deviceClass !== 0) {
            return device.deviceClass;
        }
        switch (device.type) {
        case BluezQt.Device.Computer:
            return 0x100;
        case BluezQt.Device.Phone:
            return 0x200;
        case BluezQt.Device.Keyboard:
            return 0x540;
        case BluezQt.Device.Mouse:
            return 0x580;
        case BluezQt.Device.Joypad:
        case BluezQt.Device.Tablet:
        case BluezQt.Device.Peripheral:
            return 0x500;
        case BluezQt.Device.Printer:
        case BluezQt.Device.Imaging:
            return 0x600;
        case BluezQt.Device.Headset:
            return 0x404;
        case BluezQt.Device.Headphones:
            return 0x418;
        case BluezQt.Device.AudioVideo:
        case BluezQt.Device.OtherAudio:
            return 0x400;
        }
        return 0;
    }

    function icon(device: var): string {
        const cls = classOf(device);
        const minor = cls & 0x1ffc;
        switch (cls & 0x1f00) {
        case 0x100:
            return "kernora-platform-computer";
        case 0x200:
            return "kernora-platform-phone";
        case 0x500:
            return hidIcon(minor);
        case 0x600:
            return "kernora-platform-printer";
        }
        const offers = service => device.uuids.some(uuid => uuid.toLowerCase().startsWith("0000" + service));
        if (offers("fdf0") || offers("1854")) {
            return "kernora-platform-hearing-aid";
        }
        if (offers("184e")) {
            return cls !== 0 && [0x400, 0x404, 0x410, 0x418].includes(minor) ? "kernora-platform-headset" : "kernora-platform-speakers";
        }
        if (offers("1108") || offers("111e")) {
            return "kernora-platform-headset";
        }
        if (offers("110b") || offers("110d")) {
            return "kernora-platform-headphones";
        }
        if (offers("1124") || offers("1812")) {
            return cls === 0 ? "kernora-platform-keyboard" : hidIcon(minor);
        }
        if (offers("1116")) {
            return "kernora-platform-network";
        }
        if (cls !== 0) {
            const renders = (cls & 0x40000) !== 0;
            if (renders || [0x404, 0x408, 0x420, 0x44c].includes(minor)) {
                return "kernora-platform-headset";
            }
            if ([0x414, 0x418, 0x428].includes(minor)) {
                return "kernora-platform-headphones";
            }
        }
        return "kernora-platform-bluetooth";
    }

    function busy(device: var): bool {
        return source.pending[device.address] !== undefined;
    }

    function toggle(device: var): void {
        if (shared) {
            shared.connectDevice(device);
        } else if (device.connected) {
            device.disconnectFromDevice();
        } else {
            device.connectToDevice();
        }
    }
}
