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
        .sort((a, b) => (rank(a) - rank(b)) || a.name.localeCompare(b.name))
    property var pending: ({})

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

    function icon(device: var): string {
        switch (device.type) {
        case BluezQt.Device.Headset:
        case BluezQt.Device.Headphones:
            return "audio-headphones";
        case BluezQt.Device.AudioVideo:
        case BluezQt.Device.OtherAudio:
            return "audio-speakers";
        case BluezQt.Device.Keyboard:
            return "input-keyboard";
        case BluezQt.Device.Mouse:
            return "input-mouse";
        case BluezQt.Device.Phone:
            return "smartphone";
        case BluezQt.Device.Computer:
            return "computer";
        case BluezQt.Device.Joypad:
            return "preferences-desktop-gaming";
        }
        return "preferences-system-bluetooth";
    }

    function busy(device: var): bool {
        return source.pending[device.address] === true;
    }

    function toggle(device: var): void {
        const address = device.address;
        const busy = Object.assign({}, source.pending);
        busy[address] = true;
        source.pending = busy;
        const call = device.connected ? device.disconnectFromDevice() : device.connectToDevice();
        const done = () => {
            const left = Object.assign({}, source.pending);
            delete left[address];
            source.pending = left;
        };
        if (call && call.finished) {
            call.finished.connect(done);
        } else {
            done();
        }
    }
}
