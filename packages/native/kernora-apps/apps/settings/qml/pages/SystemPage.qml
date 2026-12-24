/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    title: i18n("System")

    property var timezone: ""
    readonly property bool updating: Updates.state === Updates.Checking || Updates.state === Updates.Installing
    readonly property string channelTool: "/usr/libexec/kernora-update-channel"
    property string channel: ""
    property bool channelBusy: false
    property bool channelWanted: false
    readonly property bool demo: channel === "demo"
    readonly property string engineTool: "/usr/libexec/kernora/kdp-mode"
    property bool engineHere: false
    property bool engineOn: false
    property bool engineRuns: false
    property string engineEnd: ""
    property bool engineAsking: false
    property bool engineBusy: false
    property bool engineWanted: false
    readonly property string engineHint: {
        if (engineOn) {
            return engineRuns ? i18n("KEngine draws the screen. If something goes wrong, press Ctrl+Alt+Shift+F12")
                              : i18n("KEngine starts after a restart");
        }
        if (engineRuns) {
            return i18n("KEngine stops after a restart");
        }
        if (engineEnd === "crash") {
            return i18n("KEngine did not start and was turned off");
        }
        return engineEnd === "keys" ? i18n("KEngine was turned off with Ctrl+Alt+Shift+F12")
                                    : i18n("KEngine, the new display engine of Kernora. It is still being tested and can have bugs");
    }

    function readChannel(done: var): void {
        Process.run(page.channelTool, ["status"], (code, output) => {
            page.channel = code === 0 ? output.trim() : "";
            if (done) {
                done();
            }
        });
    }

    function setDemo(on: bool): void {
        page.channelWanted = on;
        page.channelBusy = true;
        Process.run("pkexec", [page.channelTool, "set", on ? "demo" : "stable"], code => {
            page.readChannel(() => {
                page.channelBusy = false;
                if (code === 0 && Updates.available && !page.updating) {
                    Updates.check();
                }
            });
        });
    }

    function readEngine(done: var): void {
        Process.run(page.engineTool, ["status"], (code, output) => {
            const lines = output.split("\n");
            page.engineHere = code === 0;
            page.engineOn = lines[0] === "on";
            page.engineRuns = lines.includes("running");
            page.engineEnd = (lines.find(line => line.startsWith("last ")) || "").split(" ")[2] || "";
            if (done) {
                done();
            }
        });
    }

    function setEngine(on: bool): void {
        page.engineWanted = on;
        page.engineAsking = false;
        page.engineBusy = true;
        Process.run("pkexec", [page.engineTool, on ? "on" : "off"], () => {
            page.readEngine(() => {
                page.engineBusy = false;
                if (page.engineOn === on && page.engineRuns !== on) {
                    restartDialog.open();
                }
            });
        });
    }

    Component.onCompleted: {
        DBus.getProperty("system", "org.freedesktop.timedate1", "/org/freedesktop/timedate1", "org.freedesktop.timedate1", "Timezone",
                         (ok, value) => page.timezone = ok ? value : "");
        if (!SystemInfo.live) {
            readChannel(null);
            readEngine(null);
        }
    }

    ConfigEntry { id: loginMode; file: "ksmserverrc"; group: "General"; key: "loginMode"; defaultValue: "emptySession" }

    Group {
        ListItem {
            title: i18n("Language & region")
            subtitle: Locales.languageName(Locales.language) + " · " + Locales.regionName(Locales.region)
            icon: "preferences-desktop-locale"
            accent: 3
            chevron: true
            onClicked: page.open("LanguagePage.qml", {})
        }
        ListItem {
            title: i18n("Date & time")
            subtitle: String(page.timezone).replace(/_/g, " ")
            icon: "preferences-system-time"
            accent: 3
            chevron: true
            onClicked: page.open("DateTimePage.qml", {})
        }
        ListItem {
            title: i18n("Software updates")
            subtitle: Updates.state === Updates.UpdatesAvailable
                ? i18np("%1 update available", "%1 updates available", Updates.packages.length)
                : i18n("Security fixes and new versions")
            icon: "system-software-update"
            accent: 1
            chevron: true
            onClicked: page.open("UpdatesPage.qml", {})
        }
        ListItem {
            title: i18n("Drivers")
            subtitle: i18n("Install and update drivers, see your devices")
            icon: "kernora-drivers"
            accent: 1
            chevron: true
            onClicked: Process.launchApplication("org.kernora.drivers.desktop")
        }
        ListItem {
            title: i18n("Storage")
            subtitle: i18n("Free space, trash")
            icon: "drive-harddisk"
            accent: 1
            chevron: true
            onClicked: page.open("StoragePage.qml", {})
        }
    }

    Group {
        title: i18n("Early access")
        visible: !SystemInfo.live && page.channel.length > 0

        ListItem {
            title: i18n("Demo updates")
            subtitle: page.demo
                ? i18n("You get new versions before everyone else. If you turn this off, you keep them until a normal update replaces them")
                : i18n("Get new versions before everyone else. They are still being tested and can have bugs")
            icon: "preferences-system-splash"
            iconStyle: "plain"
            checkable: true
            checked: page.channelBusy ? page.channelWanted : page.demo
            enabled: !page.channelBusy && !page.updating
            onToggled: on => page.setDemo(on)
        }
        ListItem {
            title: i18n("Experimental mode")
            subtitle: page.engineHint
            icon: "preferences-desktop-effects"
            iconStyle: "plain"
            visible: page.engineHere && (page.demo || page.engineOn || page.engineRuns)
            checkable: true
            checked: page.engineAsking || page.engineBusy ? page.engineWanted : page.engineOn
            enabled: !page.engineBusy
            onToggled: on => {
                if (on) {
                    page.engineWanted = true;
                    page.engineAsking = true;
                    engineDialog.open();
                } else {
                    page.setEngine(false);
                }
            }
        }
    }

    Group {
        title: i18n("Session")

        ChoiceItem {
            title: i18n("When you log in")
            icon: "system-run"
            iconStyle: "plain"
            options: [
                { value: "emptySession", label: i18n("Start with an empty desktop") },
                { value: "restorePreviousLogout", label: i18n("Reopen the apps that were open") }
            ]
            currentValue: loginMode.value === "restoreSavedSession" ? "restorePreviousLogout" : loginMode.value
            onSelected: value => loginMode.value = value
        }
    }

    Group {
        title: i18n("More")

        ListItem {
            title: i18n("More settings")
            subtitle: i18n("Printers, shortcuts, fonts and every other option")
            icon: "preferences-other"
            iconStyle: "plain"
            chevron: true
            onClicked: page.open("ModulesPage.qml", {})
        }
        ListItem {
            title: i18n("About Kernora")
            icon: "help-about"
            iconStyle: "plain"
            chevron: true
            onClicked: page.app.openCategory("about", "", {})
        }
    }

    Dialog {
        id: engineDialog
        icon: "preferences-desktop-effects"
        title: i18n("Turn on the experimental mode?")
        text: i18n("KEngine, the new display engine of Kernora, will draw the screen instead of KWin. It is still being tested, so something may look wrong or stop working.\n\nIf the screen stops responding, press Ctrl+Alt+Shift+F12. Kernora goes back to the usual mode and restarts.")
        acceptText: i18n("Turn on")
        onAccepted: page.setEngine(true)
        onClosed: page.engineAsking = false
    }

    Dialog {
        id: restartDialog
        icon: "system-reboot"
        title: i18n("Restart now?")
        text: page.engineOn ? i18n("The experimental mode starts after a restart.") : i18n("The usual mode comes back after a restart.")
        acceptText: i18n("Restart")
        rejectText: i18n("Later")
        onAccepted: DBus.call("session", "org.kde.LogoutPrompt", "/LogoutPrompt", "org.kde.LogoutPrompt", "promptReboot", [], null)
    }
}
