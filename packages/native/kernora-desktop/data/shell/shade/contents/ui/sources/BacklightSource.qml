/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.private.brightnesscontrolplugin

Item {
    id: root

    KeyboardBrightnessControl {
        id: control
        isSilent: true
    }

    readonly property bool available: control.isBrightnessAvailable
    readonly property bool on: control.brightness > 0

    function toggle(): void {
        control.brightness = on ? 0 : control.brightnessMax;
    }
}
