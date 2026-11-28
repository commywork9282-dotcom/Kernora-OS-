/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.private.battery

BatteryControlModel {
    id: battery

    readonly property bool hasBattery: hasInternalBatteries
    readonly property int batteryPercent: percent
    readonly property bool charging: pluggedIn && state === BatteryControlModel.Charging
    readonly property bool plugged: pluggedIn
    readonly property bool defend: pluggedIn && chargeStopThreshold > 0 && chargeStopThreshold < 100
        && state !== BatteryControlModel.Charging && percent < 100
}
