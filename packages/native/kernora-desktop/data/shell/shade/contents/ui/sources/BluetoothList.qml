/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.bluezqt as BluezQt

QtObject {
    id: source

    readonly property var manager: BluezQt.Manager
    readonly property bool available: manager.adapters.length > 0 || manager.bluetoothBlocked
    readonly property bool on: manager.bluetoothOperational
    readonly property var paired: Array.from(manager.devices)
        .filter(device => device.paired)
        .sort((a, b) => (b.connected - a.connected) || a.name.localeCompare(b.name))
    property var pending: ({})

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
