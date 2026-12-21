/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQml
import QtQuick
import QtQuick.Window
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import "m3"

PlasmoidItem {
    id: root

    preferredRepresentation: fullRepresentation
    Plasmoid.status: PlasmaCore.Types.ActiveStatus
    Plasmoid.title: i18n("Quick Settings")

    toolTipMainText: ""
    toolTipSubText: ""

    readonly property bool phone: Plasmoid.location === PlasmaCore.Types.TopEdge && !M3.classic

    Backend {
        id: shadeBackend
        phone: root.phone
    }

    ShadeController {
        id: shadeController
        inverted: Plasmoid.location === PlasmaCore.Types.TopEdge
        phone: root.phone
    }

    fullRepresentation: StatusChip {
        id: chip
        controller: shadeController
        backend: shadeBackend
        Component.onCompleted: {
            root.chip = chip;
            mediaPopup.anchor = chip.mediaPill;
        }
        onMediaRequested: mediaPopup.toggle()
    }

    MediaPopup {
        id: mediaPopup
        backend: shadeBackend
    }

    property Item chip: null
    readonly property rect screenRect: chip && chip.Screen.width > 0
        ? Qt.rect(chip.Screen.virtualX, chip.Screen.virtualY, chip.Screen.width, chip.Screen.height)
        : Plasmoid.containment ? Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 1280, 800)

    Instantiator {
        active: !root.phone
        delegate: ShadeWindow {
            controller: shadeController
            backend: shadeBackend
            anchorItem: root.chip
            screenRect: root.screenRect
        }
    }

    Instantiator {
        active: root.phone
        delegate: PhoneWindow {
            controller: shadeController
            backend: shadeBackend
            screenName: root.chip ? root.chip.Screen.name : ""
            screenRect: root.screenRect
        }
    }

    property var glowbar: null
    Component {
        id: glowbarComponent
        Glowbar {}
    }
    Connections {
        target: shadeBackend
        function onPluggedInChanged(): void {
            if (!shadeBackend.pluggedIn || !shadeBackend.hasBattery || !root.acceptActivations) {
                return;
            }
            if (root.glowbar) {
                root.glowbar.destroy();
            }
            root.glowbar = glowbarComponent.createObject(null, {
                percent: shadeBackend.batteryPercent,
                screen: root.Window.window ? root.Window.window.screen : Qt.application.screens[0]
            });
        }
    }

    property bool acceptActivations: false
    Timer {
        interval: 2000
        running: true
        onTriggered: root.acceptActivations = true
    }
    readonly property bool arranging: (Plasmoid.containment?.corona?.editMode ?? false) || (Plasmoid.containment?.userConfiguring ?? false)
    onArrangingChanged: arrangingTimer.restart()
    Timer {
        id: arrangingTimer
        interval: 1500
    }
    onExpandedChanged: {
        if (root.acceptActivations && !root.arranging && !arrangingTimer.running) {
            shadeController.toggle();
        }
    }
}
