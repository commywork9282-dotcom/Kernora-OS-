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
        visible: icons.backend.dndOn
        source: "kernora-bar-dnd"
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
        visible: icons.wifiLevel < 0
        source: icons.wiredConnected ? "kernora-bar-ethernet" : "kernora-bar-wifi-off"
        color: icons.ink
    }
    WifiSignal {
        visible: icons.wifiLevel >= 0
        level: Math.max(0, icons.wifiLevel)
        error: icons.backend.networkIcon.includes("-limited")
        color: icons.ink
        iconScale: 1.2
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
