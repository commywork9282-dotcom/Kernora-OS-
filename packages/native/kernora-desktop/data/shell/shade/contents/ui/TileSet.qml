/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.workspace.keyboardlayout as Keyboards
import org.kernora.system
import "m3"

Item {
    id: set

    required property QtObject backend

    signal detailRequested(string name)
    signal closeRequested()

    visible: false

    Keyboards.KeyboardLayout {
        id: keyboard
    }

    readonly property var currentLayout: keyboard.layoutsList.length > keyboard.layout ? keyboard.layoutsList[keyboard.layout] : null

    readonly property var defaultLayout: [
        ["internet", 2], ["bluetooth", 2],
        ["quickshare", 2], ["dnd", 2],
        ["dark", 2], ["airplane", 1], ["night", 1],
        ["saver", 1], ["screenshot", 1], ["mic", 1], ["cast", 1],
        ["sound", 2], ["keyboard", 2],
        ["hotspot", 1], ["backlight", 1], ["awake", 1], ["lock", 1],
        ["invert", 1], ["colors", 1], ["font", 1], ["notes", 1],
        ["calculator", 1]
    ]

    readonly property var categories: [
        { name: i18n("Connectivity"), icon: "network-wireless-on", tiles: ["internet", "bluetooth", "airplane", "hotspot", "quickshare", "cast"] },
        { name: i18n("Utilities"), icon: "configure", tiles: ["dnd", "screenshot", "sound", "saver", "awake", "keyboard", "backlight", "calculator", "notes", "lock"] },
        { name: i18n("Display"), icon: "display-brightness", tiles: ["dark", "night"] },
        { name: i18n("Accessibility"), icon: "preferences-desktop-accessibility", tiles: ["font", "colors", "invert"] },
        { name: i18n("Privacy"), icon: "kernora-tiles-privacy", tiles: ["mic"] }
    ]

    readonly property var names: ({
        internet: i18n("Wi-Fi"),
        bluetooth: i18n("Bluetooth"),
        screenshot: i18n("Screen capture"),
        dnd: i18n("Do Not Disturb"),
        quickshare: i18n("Quick Share"),
        mic: i18n("Mic access"),
        dark: i18n("Dark theme"),
        keyboard: i18n("Keyboard"),
        sound: i18n("Sound"),
        night: i18n("Night Light"),
        airplane: i18n("Airplane Mode"),
        awake: i18n("Keep Awake"),
        saver: i18n("Battery Saver"),
        cast: i18n("Cast"),
        hotspot: i18n("Hotspot"),
        backlight: i18n("Keyboard light"),
        invert: i18n("Color inversion"),
        colors: i18n("Color correction"),
        font: i18n("Font size"),
        notes: i18n("Notes"),
        calculator: i18n("Calculator"),
        lock: i18n("Lock screen")
    })

    readonly property var icons: ({
        internet: "network-wireless-on",
        bluetooth: "bluetooth",
        screenshot: "kernora-screen-capture",
        dnd: "dnd",
        quickshare: "kernora-quickshare",
        mic: "audio-input-microphone",
        dark: "kernora-tile-darktheme",
        keyboard: "kernora-tile-keyboard",
        sound: "audio-volume-high",
        night: "redshift-status-on",
        airplane: "airplane-mode",
        awake: "kernora-tile-caffeine",
        saver: "battery-profile-powersave",
        cast: "kernora-tile-cast",
        hotspot: "network-wireless-hotspot",
        backlight: "kernora-tile-backlight",
        invert: "kernora-tile-invert",
        colors: "kernora-tile-colors",
        font: "kernora-tile-fontsize",
        notes: "kernora-tile-notes",
        calculator: "kernora-tile-calculator",
        lock: "kernora-tile-lock"
    })

    readonly property var components: ({
        internet: internetTile,
        bluetooth: bluetoothTile,
        screenshot: screenshotTile,
        dnd: dndTile,
        quickshare: quickshareTile,
        mic: micTile,
        dark: darkTile,
        keyboard: keyboardTile,
        sound: soundTile,
        night: nightTile,
        airplane: airplaneTile,
        awake: awakeTile,
        saver: saverTile,
        cast: castTile,
        hotspot: hotspotTile,
        backlight: backlightTile,
        invert: invertTile,
        colors: colorsTile,
        font: fontTile,
        notes: notesTile,
        calculator: calculatorTile,
        lock: lockTile
    })

    Component {
        id: internetTile
        MTile {
            icon: set.backend.internetIcon
            title: set.backend.wifiAvailable ? i18n("Wi-Fi") : i18n("Internet")
            subtitle: set.backend.internetOn ? set.backend.internetSubtitle : ""
            available: set.backend.internetAvailable
            checked: set.backend.internetOn
            hasDetails: true
            onToggled: set.backend.internetToggles ? set.backend.toggleInternet() : set.detailRequested("internet")
            onDetailsRequested: set.detailRequested("internet")
        }
    }
    Component {
        id: bluetoothTile
        MTile {
            symbol: "bluetooth"
            icon: set.backend.btOn ? "bluetooth" : "bluetooth-disabled"
            iconOn: "kernora-tile-bluetooth-on"
            title: i18n("Bluetooth")
            subtitle: set.backend.btOn ? set.backend.btSubtitle : ""
            available: set.backend.btAvailable
            checked: set.backend.btOn
            hasDetails: true
            onToggled: set.backend.toggleBluetooth()
            onDetailsRequested: set.detailRequested("bluetooth")
        }
    }
    Component {
        id: screenshotTile
        MTile {
            toggleable: false
            icon: "kernora-screen-capture"
            title: i18n("Screen capture")
            checked: false
            onToggled: {
                set.closeRequested();
                set.backend.takeScreenshot();
            }
        }
    }
    Component {
        id: dndTile
        MTile {
            symbol: "dnd"
            icon: "dnd"
            iconOn: "kernora-tile-dnd-on"
            title: i18n("Do Not Disturb")
            available: set.backend.dndAvailable
            checked: set.backend.dndOn
            hasDetails: true
            onToggled: set.backend.toggleDnd()
            onDetailsRequested: {
                set.backend.openSettings("notifications");
                set.closeRequested();
            }
        }
    }
    Component {
        id: quickshareTile
        MTile {
            readonly property string mode: QuickShare.visibility
            icon: "kernora-quickshare"
            iconOn: "kernora-tile-quickshare-on"
            title: i18n("Quick Share")
            subtitle: !QuickShare.enabled ? ""
                : mode === "temporary" ? i18n("Everyone, %1", QuickShare.visibleFor > 60
                    ? i18nc("minutes left, short", "%1m", Math.ceil(QuickShare.visibleFor / 60))
                    : i18nc("seconds left, short", "%1s", Math.max(1, QuickShare.visibleFor)))
                : mode === "everyone" ? i18n("Everyone")
                : i18n("Hidden")
            available: QuickShare.available
            checked: QuickShare.enabled
            onToggled: set.detailRequested("quickshare")
        }
    }
    Component {
        id: micTile
        MTile {
            icon: set.backend.micMuted ? "kernora-tile-mic-off" : "audio-input-microphone"
            title: i18n("Mic access")
            subtitle: set.backend.micMuted ? i18nc("microphone state", "Blocked") : i18nc("microphone state", "Available")
            available: set.backend.micAvailable
            checked: !set.backend.micMuted
            onToggled: set.backend.toggleMic()
        }
    }
    Component {
        id: darkTile
        MTile {
            symbol: "dark"
            icon: "kernora-tile-darktheme"
            title: i18n("Dark theme")
            subtitle: set.backend.themeBusy ? i18n("Switching…") : ""
            available: set.backend.themeAvailable
            checked: set.backend.darkOn
            onToggled: set.backend.toggleDark()
        }
    }
    Component {
        id: keyboardTile
        MTile {
            toggleable: false
            icon: "kernora-tile-keyboard"
            title: i18n("Keyboard")
            subtitle: set.currentLayout ? (set.currentLayout.longName || set.currentLayout.displayName || set.currentLayout.shortName) : ""
            checked: false
            onToggled: set.detailRequested("keyboard")
        }
    }
    Component {
        id: soundTile
        MTile {
            icon: set.backend.soundMuted ? "audio-volume-muted" : "audio-volume-high"
            title: i18n("Sound")
            subtitle: set.backend.soundMuted ? i18n("Muted") : set.backend.outputName
            available: set.backend.soundAvailable
            checked: !set.backend.soundMuted
            hasDetails: true
            onToggled: set.backend.toggleMute()
            onDetailsRequested: set.detailRequested("audio")
        }
    }
    Component {
        id: nightTile
        MTile {
            symbol: "night"
            icon: "redshift-status-on"
            iconOn: "kernora-tile-nightlight-on"
            title: i18n("Night Light")
            subtitle: set.backend.nightNeedsSetup ? set.backend.nightSubtitle : ""
            available: set.backend.nightAvailable
            checked: set.backend.nightOn
            onToggled: {
                if (set.backend.nightNeedsSetup) {
                    set.closeRequested();
                }
                set.backend.toggleNight();
            }
        }
    }
    Component {
        id: airplaneTile
        MTile {
            symbol: "airplane"
            icon: "airplane-mode"
            iconOn: "kernora-tile-airplane-on"
            title: i18n("Airplane Mode")
            available: set.backend.airplaneAvailable
            checked: set.backend.airplaneOn
            onToggled: set.backend.toggleAirplane()
        }
    }
    Component {
        id: awakeTile
        MTile {
            icon: "kernora-tile-caffeine"
            iconOn: "kernora-tile-caffeine-on"
            title: i18n("Keep Awake")
            available: set.backend.awakeAvailable
            checked: set.backend.awakeOn
            onToggled: set.backend.toggleAwake()
        }
    }
    Component {
        id: saverTile
        MTile {
            icon: "battery-profile-powersave"
            iconOn: "kernora-tile-powersave-on"
            title: i18n("Battery Saver")
            available: set.backend.saverAvailable
            checked: set.backend.powerSaver
            onToggled: set.backend.toggleSaver()
        }
    }
    Component {
        id: castTile
        MTile {
            toggleable: false
            icon: "kernora-tile-cast"
            title: i18n("Cast")
            subtitle: i18n("Second screen")
            onToggled: {
                set.closeRequested();
                set.backend.castScreen();
            }
        }
    }
    Component {
        id: hotspotTile
        MTile {
            icon: "network-wireless-hotspot"
            iconOn: "kernora-tile-hotspot-on"
            title: i18n("Hotspot")
            available: set.backend.hotspotAvailable
            checked: set.backend.hotspotOn
            hasDetails: true
            onToggled: set.backend.toggleHotspot()
            onDetailsRequested: {
                set.backend.openSettings("kcm_networkmanagement");
                set.closeRequested();
            }
        }
    }
    Component {
        id: backlightTile
        MTile {
            icon: "kernora-tile-backlight"
            iconOn: "kernora-tile-backlight-on"
            title: i18n("Keyboard light")
            available: set.backend.backlightAvailable
            checked: set.backend.backlightOn
            onToggled: set.backend.toggleBacklight()
        }
    }
    Component {
        id: invertTile
        MTile {
            icon: "kernora-tile-invert"
            iconOn: "kernora-tile-invert-on"
            title: i18n("Color inversion")
            available: set.backend.invertAvailable
            checked: set.backend.invertOn
            onToggled: set.backend.toggleInvert()
        }
    }
    Component {
        id: colorsTile
        MTile {
            icon: "kernora-tile-colors"
            iconOn: "kernora-tile-colors-on"
            title: i18n("Color correction")
            available: set.backend.colorsAvailable
            checked: set.backend.colorsOn
            onToggled: set.backend.toggleColors()
        }
    }
    Component {
        id: fontTile
        MTile {
            toggleable: false
            icon: "kernora-tile-fontsize"
            title: i18n("Font size")
            onToggled: {
                set.backend.openSettings("kcm_fonts");
                set.closeRequested();
            }
        }
    }
    Component {
        id: notesTile
        MTile {
            toggleable: false
            icon: "kernora-tile-notes"
            title: i18n("Notes")
            onToggled: {
                set.closeRequested();
                set.backend.launch("kernora-editor");
            }
        }
    }
    Component {
        id: calculatorTile
        MTile {
            toggleable: false
            icon: "kernora-tile-calculator"
            title: i18n("Calculator")
            onToggled: {
                set.closeRequested();
                set.backend.launch("kernora-calculator");
            }
        }
    }
    Component {
        id: lockTile
        MTile {
            toggleable: false
            icon: "kernora-tile-lock"
            title: i18n("Lock screen")
            available: set.backend.canLock
            onToggled: {
                set.closeRequested();
                set.backend.lock();
            }
        }
    }
}
