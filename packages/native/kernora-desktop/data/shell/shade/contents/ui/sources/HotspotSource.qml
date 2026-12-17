/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.networkmanagement as PlasmaNM

Item {
    id: root

    readonly property bool available: handler.hotspotSupported
    property bool on: false

    Component.onCompleted: on = PlasmaNM.Configuration.hotspotConnectionPath.length > 0

    PlasmaNM.Handler {
        id: handler
        onHotspotCreated: root.on = true
        onHotspotDisabled: root.on = false
    }

    function toggle(): void {
        if (on) {
            handler.stopHotspot();
        } else {
            handler.createHotspot();
        }
    }
}
