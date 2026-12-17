/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import "m3"

RowLayout {
    id: icons

    required property QtObject backend
    property color ink: M3.surfaceContent

    readonly property bool wiredConnected: backend.network ? backend.network.wiredConnected : false
    readonly property bool vpn: backend.networkIcon.includes("-locked")
    readonly property int wifiLevel: {
        const name = backend.networkIcon;
        if (wiredConnected || !name.startsWith("network-wireless") || name.includes("offline")
                || name.includes("disabled") || name.includes("disconnected") || name.includes("available")) {
            return -1;
        }
        if (name.includes("acquiring") || name.includes("none")) {
            return 0;
        }
        const match = name.match(/^network-wireless-(?:connected-|signal-)?(\d+)/);
        if (match) {
            const strength = Number(match[1]);
            return strength >= 100 ? 4 : strength >= 80 ? 3 : strength >= 60 ? 2 : strength >= 40 ? 1 : 0;
        }
        return name.includes("weak") ? 1 : name.includes("ok") ? 2 : name.includes("good") ? 3 : 4;
    }

    spacing: 6

    MIcon {
        size: 18
        visible: icons.vpn
        source: "kernora-bar-vpn"
        color: icons.ink
    }
    MIcon {
        size: 18
        visible: icons.backend.btOn && icons.backend.btDevice.length > 0
        source: "kernora-bar-bluetooth"
        color: icons.ink
    }
    MIcon {
        size: 18
        visible: icons.backend.soundMuted && icons.backend.soundAvailable
        source: "kernora-bar-volume-off"
        color: icons.ink
    }
    MIcon {
        size: 18
        visible: icons.backend.dndOn
        source: "kernora-bar-dnd"
        color: icons.ink
    }
    MIcon {
        size: 18
        visible: icons.backend.hotspotOn
        source: "kernora-bar-hotspot"
        color: icons.ink
    }
    Item {
        visible: icons.wiredConnected || (icons.wifiLevel < 0 && !icons.backend.airplaneOn && !icons.backend.hotspotOn)
        implicitWidth: noInternet.visible ? 20 : 18
        implicitHeight: 18

        MIcon {
            size: 18
            source: icons.wiredConnected ? "kernora-bar-ethernet" : "kernora-bar-wifi-off"
            color: icons.ink
        }
        Item {
            id: noInternet
            x: 18.2
            visible: icons.wiredConnected && icons.backend.networkIcon.includes("-limited")

            Rectangle {
                y: 7.4
                width: 1.6
                height: 6
                color: icons.ink
                antialiasing: true
            }
            Rectangle {
                y: 14.8
                width: 1.6
                height: 1.6
                color: icons.ink
                antialiasing: true
            }
        }
    }
    WifiSignal {
        visible: icons.wifiLevel >= 0
        level: Math.max(0, icons.wifiLevel)
        error: icons.backend.networkIcon.includes("-limited")
        color: icons.ink
        iconScale: 1.2
    }
    MIcon {
        size: 18
        visible: icons.backend.airplaneOn
        source: "kernora-bar-airplane"
        color: icons.ink
    }
    UnifiedBattery {
        Layout.leftMargin: 2
        visible: icons.backend.hasBattery
        level: icons.backend.batteryPercent
        charging: icons.backend.pluggedIn
        powerSave: icons.backend.powerSaver
        defend: icons.backend.batteryDefend
        darkTheme: icons.ink.hslLightness > 0.5
        iconScale: 1.2
    }
}
