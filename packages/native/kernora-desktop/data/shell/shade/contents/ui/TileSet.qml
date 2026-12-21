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

    property bool dialogs: false

    signal detailRequested(string name, Item tile)
    signal closeRequested()

    visible: false

    function openSettings(module: string): void {
        backend.openSettings(module);
        closeRequested();
    }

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
        { name: i18n("Utilities"), icon: "configure", tiles: ["dnd", "sound", "saver", "awake", "keyboard", "backlight", "calculator", "notes", "lock"] },
        { name: i18n("Display"), icon: "display-brightness", tiles: ["dark", "font", "night", "screenshot"] },
        { name: i18n("Privacy"), icon: "kernora-tiles-privacy", tiles: ["mic"] },
        { name: i18n("Accessibility"), icon: "preferences-desktop-accessibility", tiles: ["colors", "invert"] }
    ]

    readonly property var names: ({
        internet: set.backend.wifiAvailable || !set.dialogs ? i18n("Wi-Fi") : i18n("Internet"),
        bluetooth: i18n("Bluetooth"),
        screenshot: i18n("Screen capture"),
        dnd: set.dialogs ? i18n("Modes") : i18n("Do Not Disturb"),
        quickshare: i18n("Quick Share"),
        mic: i18n("Mic access"),
        dark: i18n("Dark theme"),
        keyboard: i18n("Keyboard"),
        sound: i18n("Sound"),
        night: i18n("Night Light"),
        airplane: i18n("Airplane mode"),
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
        dnd: set.dialogs ? "kernora-tile-dnd-on" : "dnd",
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

    readonly property var symbols: ({
        bluetooth: "bluetooth",
        screenshot: "record",
        mic: "mic",
        dark: "dark",
        night: "night",
        airplane: "airplane",
        saver: "saver",
        hotspot: "hotspot",
        invert: "invert",
        colors: "colors",
        font: "font",
        notes: "notes"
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
            id: internetItem
            readonly property QtObject wifi: set.dialogs && set.backend.wifiAvailable ? set.backend.network : null
            readonly property bool linked: wifi !== null && wifi.wifiPhase.length === 0 && wifi.wifiOn && wifi.wifiRow !== null
            symbol: !wifi || linked ? "" : wifi.wifiPhase === "scanning" ? "wifi_connecting" : "wifi"
            symbolOn: wifi !== null && wifi.wifiOn
            glyph: linked ? wifiGlyph : null
            icon: linked ? wifi.wifiRow.icon : !M3.classic && set.backend.internetIcon.startsWith("network-wired") ? "kernora-platform-ethernet" : set.backend.internetIcon
            title: wifi || (set.backend.wifiAvailable && !set.backend.wiredOn) ? i18n("Wi-Fi") : i18n("Internet")
            subtitle: wifi ? wifi.wifiState : set.backend.internetOn ? set.backend.internetSubtitle : ""
            available: set.backend.internetAvailable
            checked: wifi ? wifi.wifiActive : set.backend.internetOn
            hasDetails: true
            onToggled: wifi ? wifi.tapWifi() : set.backend.internetToggles ? set.backend.toggleInternet() : set.detailRequested("internet", internetItem)
            onDetailsRequested: set.detailRequested("internet", internetItem)
            onSettingsRequested: set.openSettings("network")
        }
    }
    Component {
        id: wifiGlyph
        WifiSignal {
            level: set.backend.network ? set.backend.network.wifiLevel : 4
            error: set.backend.network ? set.backend.network.wifiLimited : false
            iconScale: error ? 1.333 : 1.647
        }
    }
    Component {
        id: bluetoothTile
        MTile {
            id: bluetoothItem
            symbol: "bluetooth"
            icon: set.backend.btOn ? "bluetooth" : "bluetooth-disabled"
            iconOn: "kernora-tile-bluetooth-on"
            symbolMode: M3.classic ? (set.backend.btOn ? "on" : "off") : set.backend.btPhase
            title: !M3.classic && set.backend.btDevice.length > 0 ? set.backend.btDevice : i18n("Bluetooth")
            subtitle: M3.classic ? (set.backend.btOn ? set.backend.btSubtitle : "") : set.backend.btStatus
            available: set.backend.btAvailable
            checked: M3.classic ? set.backend.btOn : set.backend.btShown
            hasDetails: true
            onToggled: set.backend.toggleBluetooth()
            onDetailsRequested: set.detailRequested("bluetooth", bluetoothItem)
            onSettingsRequested: set.openSettings("bluetooth")
        }
    }
    Component {
        id: screenshotTile
        MTile {
            symbol: "record"
            toggleable: false
            icon: "kernora-screen-capture"
            title: i18n("Screen capture")
            subtitle: M3.classic ? "" : i18nc("starts a screen capture", "Start")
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
            id: dndItem
            symbol: set.dialogs ? "" : "dnd"
            icon: set.dialogs ? "kernora-tile-dnd-on" : "dnd"
            iconOn: set.dialogs ? "" : "kernora-tile-dnd-on"
            title: set.dialogs && !set.backend.dndOn ? i18n("Modes") : i18n("Do Not Disturb")
            subtitle: set.dialogs && set.backend.dndOn ? i18nc("state of a mode", "On") : ""
            available: set.backend.dndAvailable
            checked: set.backend.dndOn
            hasDetails: true
            onToggled: set.backend.toggleDnd()
            onDetailsRequested: set.dialogs ? set.detailRequested("modes", dndItem) : set.openSettings("notifications")
            onSettingsRequested: set.openSettings("notifications")
        }
    }
    Component {
        id: quickshareTile
        MTile {
            id: quickshareItem
            readonly property string mode: QuickShare.visibility
            readonly property bool visibleNow: QuickShare.enabled && (mode === "temporary" || mode === "everyone")
            toggleable: !set.dialogs
            icon: "kernora-quickshare"
            iconOn: set.dialogs ? "" : "kernora-tile-quickshare-on"
            title: i18n("Quick Share")
            subtitle: !QuickShare.enabled ? ""
                : mode === "temporary" ? i18n("Everyone, %1", QuickShare.visibleFor > 60
                    ? i18nc("minutes left, short", "%1m", Math.ceil(QuickShare.visibleFor / 60))
                    : i18nc("seconds left, short", "%1s", Math.max(1, QuickShare.visibleFor)))
                : mode === "everyone" ? i18n("Everyone")
                : set.dialogs ? "" : i18n("Hidden")
            available: QuickShare.available
            checked: set.dialogs ? visibleNow : QuickShare.enabled
            onToggled: {
                if (set.dialogs) {
                    set.closeRequested();
                    set.backend.openQuickShare();
                } else {
                    set.detailRequested("quickshare", quickshareItem);
                }
            }
            onSettingsRequested: set.openSettings("quickshare")
        }
    }
    Component {
        id: micTile
        MTile {
            symbol: "mic"
            icon: set.backend.micMuted ? "kernora-tile-mic-off" : "audio-input-microphone"
            title: i18n("Mic access")
            subtitle: set.backend.micMuted ? i18nc("microphone state", "Blocked") : i18nc("microphone state", "Available")
            available: set.backend.micAvailable
            checked: !set.backend.micMuted
            onToggled: set.backend.toggleMic()
            onSettingsRequested: set.openSettings("kcm_pulseaudio")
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
            onSettingsRequested: set.openSettings("appearance")
        }
    }
    Component {
        id: keyboardTile
        MTile {
            id: keyboardItem
            toggleable: false
            icon: "kernora-tile-keyboard"
            title: i18n("Keyboard")
            subtitle: set.currentLayout ? (set.currentLayout.longName || set.currentLayout.displayName || set.currentLayout.shortName) : ""
            checked: false
            onToggled: set.detailRequested("keyboard", keyboardItem)
            onSettingsRequested: set.openSettings("input")
        }
    }
    Component {
        id: soundTile
        MTile {
            id: soundItem
            icon: set.backend.soundMuted ? "audio-volume-muted" : "audio-volume-high"
            title: i18n("Sound")
            subtitle: set.backend.soundMuted ? i18n("Muted") : set.backend.outputName
            available: set.backend.soundAvailable
            checked: !set.backend.soundMuted
            hasDetails: true
            onToggled: set.backend.toggleMute()
            onDetailsRequested: set.detailRequested("audio", soundItem)
            onSettingsRequested: set.openSettings("sound")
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
            onSettingsRequested: set.openSettings("kcm_nightlight")
        }
    }
    Component {
        id: airplaneTile
        MTile {
            symbol: "airplane"
            icon: "airplane-mode"
            iconOn: "kernora-tile-airplane-on"
            title: i18n("Airplane mode")
            available: set.backend.airplaneAvailable
            checked: set.backend.airplaneOn
            onToggled: set.backend.toggleAirplane()
            onSettingsRequested: set.openSettings("network")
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
            onSettingsRequested: set.openSettings("power")
        }
    }
    Component {
        id: saverTile
        MTile {
            symbol: "saver"
            icon: "battery-profile-powersave"
            iconOn: "kernora-tile-powersave-on"
            title: i18n("Battery Saver")
            available: set.backend.saverAvailable && (M3.classic || set.backend.powerSaver || !set.backend.hasBattery || !set.backend.pluggedIn)
            checked: set.backend.powerSaver
            onToggled: set.backend.toggleSaver()
            onSettingsRequested: set.openSettings("power")
        }
    }
    Component {
        id: castTile
        MTile {
            toggleable: false
            icon: "kernora-tile-cast"
            title: i18n("Cast")
            subtitle: M3.classic ? i18n("Second screen") : ""
            onToggled: {
                set.closeRequested();
                set.backend.castScreen();
            }
            onSettingsRequested: set.openSettings("kcm_kscreen")
        }
    }
    Component {
        id: hotspotTile
        MTile {
            symbol: "hotspot"
            icon: "network-wireless-hotspot"
            iconOn: "kernora-tile-hotspot-on"
            title: i18n("Hotspot")
            available: set.backend.hotspotAvailable
            checked: set.backend.hotspotOn
            hasDetails: M3.classic
            onToggled: set.backend.toggleHotspot()
            onDetailsRequested: set.openSettings("kcm_networkmanagement")
            onSettingsRequested: set.openSettings("kcm_networkmanagement")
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
            onSettingsRequested: set.openSettings("kcm_keyboard")
        }
    }
    Component {
        id: invertTile
        MTile {
            symbol: "invert"
            icon: "kernora-tile-invert"
            iconOn: "kernora-tile-invert-on"
            title: i18n("Color inversion")
            available: set.backend.invertAvailable
            checked: set.backend.invertOn
            onToggled: set.backend.toggleInvert()
            onSettingsRequested: set.openSettings("accessibility")
        }
    }
    Component {
        id: colorsTile
        MTile {
            symbol: "colors"
            icon: "kernora-tile-colors"
            iconOn: "kernora-tile-colors-on"
            title: i18n("Color correction")
            available: set.backend.colorsAvailable
            checked: set.backend.colorsOn
            onToggled: set.backend.toggleColors()
            onSettingsRequested: set.openSettings("accessibility")
        }
    }
    Component {
        id: fontTile
        MTile {
            id: fontItem
            symbol: "font"
            toggleable: false
            checked: set.dialogs
            icon: "kernora-tile-fontsize"
            title: i18n("Font size")
            onToggled: set.dialogs ? set.detailRequested("font", fontItem) : set.openSettings("kcm_fonts")
            onSettingsRequested: set.openSettings("kcm_fonts")
        }
    }
    Component {
        id: notesTile
        MTile {
            symbol: "notes"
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
            onSettingsRequested: set.openSettings("kcm_screenlocker")
        }
    }
}
