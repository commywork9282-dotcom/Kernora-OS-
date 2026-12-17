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
    property real factor: 1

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

    spacing: (M3.classic ? 6 : 4) * factor

    MIcon {
        size: Math.round(18 * icons.factor)
        visible: icons.vpn
        source: "kernora-bar-vpn"
        color: icons.ink
    }
    MIcon {
        size: Math.round(18 * icons.factor)
        visible: icons.backend.btOn && icons.backend.btDevice.length > 0
        source: "kernora-bar-bluetooth"
        color: icons.ink
    }
    MIcon {
        size: Math.round(18 * icons.factor)
        visible: icons.backend.soundMuted && icons.backend.soundAvailable
        source: "kernora-bar-volume-off"
        color: icons.ink
    }
    Item {
        visible: icons.backend.dndOn
        implicitWidth: Math.round(18 * icons.factor)
        implicitHeight: implicitWidth

        MIcon {
            anchors.centerIn: parent
            size: Math.round((M3.classic ? 18 : 18 * 24 / 29) * icons.factor)
            source: "kernora-bar-dnd"
            color: icons.ink
        }
    }
    MIcon {
        size: Math.round(18 * icons.factor)
        visible: icons.backend.hotspotOn
        source: "kernora-bar-hotspot"
        color: icons.ink
    }
    Item {
        visible: icons.wiredConnected || (icons.wifiLevel < 0 && !icons.backend.airplaneOn && !icons.backend.hotspotOn)
        implicitWidth: (noInternet.visible ? 20 : 18) * icons.factor
        implicitHeight: 18 * icons.factor

        MIcon {
            size: Math.round(18 * icons.factor)
            source: icons.wiredConnected ? "kernora-bar-ethernet" : "kernora-bar-wifi-off"
            color: icons.ink
        }
        Item {
            id: noInternet
            x: 18.2 * icons.factor
            visible: icons.wiredConnected && icons.backend.networkIcon.includes("-limited")

            Rectangle {
                y: 7.4 * icons.factor
                width: 1.6 * icons.factor
                height: 6 * icons.factor
                color: icons.ink
                antialiasing: true
            }
            Rectangle {
                y: 14.8 * icons.factor
                width: 1.6 * icons.factor
                height: 1.6 * icons.factor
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
        iconScale: 1.2 * icons.factor
    }
    MIcon {
        size: Math.round(18 * icons.factor)
        visible: icons.backend.airplaneOn
        source: "kernora-bar-airplane"
        color: icons.ink
    }
    UnifiedBattery {
        Layout.leftMargin: 2 * icons.factor
        visible: icons.backend.hasBattery
        level: icons.backend.batteryPercent
        charging: icons.backend.pluggedIn
        powerSave: icons.backend.powerSaver
        defend: icons.backend.batteryDefend
        darkTheme: icons.ink.hslLightness > 0.5
        iconScale: 1.2 * icons.factor
    }
}
