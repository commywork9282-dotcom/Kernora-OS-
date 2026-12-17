/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.bluezqt as BluezQt

QtObject {
    id: root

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
    readonly property string device: connected.length > 0 ? connected[0].name : ""
    readonly property string status: {
        if (connected.length === 0) {
            return "";
        }
        if (connected.length > 1) {
            return i18np("%1 device", "%1 devices", connected.length);
        }
        const first = connected[0];
        if (first.battery) {
            return i18n("%1% battery", first.battery.percentage);
        }
        switch (first.type) {
        case BluezQt.Device.Headset:
            return i18nc("kind of Bluetooth device", "Headset");
        case BluezQt.Device.Headphones:
        case BluezQt.Device.AudioVideo:
        case BluezQt.Device.OtherAudio:
            return i18nc("kind of Bluetooth device", "Audio");
        case BluezQt.Device.Keyboard:
        case BluezQt.Device.Mouse:
        case BluezQt.Device.Joypad:
            return i18nc("kind of Bluetooth device", "Input");
        }
        return "";
    }

    function toggle(): void {
        const enable = !on;
        BluezQt.Manager.bluetoothBlocked = !enable;
        BluezQt.Manager.adapters.forEach(adapter => {
            adapter.powered = enable;
        });
    }
}
