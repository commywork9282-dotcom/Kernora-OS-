/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    title: i18n("Home settings")

    property int iconSize: 3
    property int sortMode: 0
    property bool locked: false
    property bool desktopFound: false

    NotificationManager.Settings {
        id: notifications
        live: true
    }

    ConfigEntry {
        id: addIcons
        file: "kernorarc"
        group: "Home"
        key: "addAppIcons"
        defaultValue: "true"
    }

    function readDesktop(): void {
        const script = "var list = desktops().filter(function (d) { return d.screen >= 0; }); "
            + "if (list.length === 0) { list = desktops(); } "
            + "list.sort(function (a, b) { return a.screen - b.screen; }); "
            + "var d = list[0]; var out = null; "
            + "if (d) { d.currentConfigGroup = ['General']; "
            + "out = { iconSize: d.readConfig('iconSize', 3), sortMode: d.readConfig('sortMode', 0), locked: d.readConfig('locked', false) }; } "
            + "print(JSON.stringify(out));";
        DBus.call("session", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript",
                  [{ type: "s", value: script }], (ok, result) => {
            let values = null;
            if (ok) {
                try {
                    values = JSON.parse(String(result).trim());
                } catch (error) {
                    values = null;
                }
            }
            page.desktopFound = values !== null;
            if (values !== null) {
                page.iconSize = Number(values.iconSize);
                page.sortMode = Number(values.sortMode);
                page.locked = values.locked === true || String(values.locked) === "true";
            }
        });
    }

    function writeDesktop(key: string, value: var): void {
        const literal = typeof value === "boolean" ? (value ? "true" : "false") : String(Math.round(value));
        DBus.call("session", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript",
                  [{ type: "s", value: "desktops().forEach(function (d) { d.currentConfigGroup = ['General']; "
                      + "d.writeConfig('" + key + "', " + literal + "); });" }],
                  ok => {
                      if (!ok) {
                          page.notify(i18n("The Home screen could not be changed."));
                          page.readDesktop();
                      }
                  });
    }

    readonly property string layoutTool: "/usr/libexec/kernora-panel-layout"
    property bool layoutBusy: false
    property bool layoutAvailable: false
    property string layoutStyle: "statusbar"
    property string panelShape: "square"
    property string buttonShape: "square"

    function readLayoutOutput(code: int, output: string): void {
        const values = {};
        for (const line of String(output).split("\n")) {
            const at = line.indexOf("=");
            if (at > 0) {
                values[line.slice(0, at).trim()] = line.slice(at + 1).trim();
            }
        }
        page.layoutAvailable = code === 0 && values.dock === "yes";
        if (page.layoutAvailable) {
            page.layoutStyle = values.style === "classic" ? "classic" : "statusbar";
            page.panelShape = values.panel === "round" ? "round" : "square";
            page.buttonShape = values.shape === "round" ? "round" : "square";
        }
    }

    function readLayout(): void {
        if (layoutBusy) {
            return;
        }
        Process.run(layoutTool, ["status"], (code, output) => page.readLayoutOutput(code, output));
    }

    function changeLayout(arguments_: var): void {
        if (layoutBusy) {
            return;
        }
        layoutBusy = true;
        Process.run(layoutTool, arguments_, (code, output) => {
            page.layoutBusy = false;
            page.readLayoutOutput(code, output);
            if (code !== 0) {
                page.notify(i18n("The panel could not be changed."));
            }
            page.updatePanelOpacity("");
        });
    }

    property bool panelBusy: false
    property bool panelAvailable: false
    property bool panelTranslucent: false
    property string panelWanted: ""

    function updatePanelOpacity(mode: string): void {
        if (panelBusy) {
            return;
        }
        panelBusy = true;
        const request = ({ opaque: 1, translucent: 2 })[mode];
        const write = request === undefined ? ""
            : "launchers.forEach(function (widget) { widget.currentConfigGroup = ['General']; "
              + "widget.writeConfig('panelOpacityRequest', '" + request + ":" + Date.now() + "'); }); ";
        const script = "print(JSON.stringify(panels().map(function (panel) { "
            + "var launchers = panel.widgets('org.kernora.launcher'); " + write
            + "return launchers.length > 0 ? panel.opacity : ''; })));";
        DBus.call("session", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript",
                  [{ type: "s", value: script }], (ok, result) => {
            page.panelBusy = false;
            let modes = [];
            if (ok) {
                try {
                    modes = JSON.parse(String(result).trim()).filter(value => value !== "");
                    ok = modes.every(value => ["opaque", "translucent", "adaptive"].includes(value));
                } catch (error) {
                    ok = false;
                }
            }
            page.panelAvailable = ok && modes.length > 0;
            if (request !== undefined) {
                page.panelWanted = mode;
                page.panelTranslucent = mode === "translucent";
                panelCheck.restart();
                return;
            }
            if (page.panelAvailable) {
                page.panelTranslucent = modes.every(value => value !== "opaque");
            }
            if (page.panelWanted && (!page.panelAvailable || modes.some(value => value !== page.panelWanted))) {
                page.notify(i18n("The panel transparency could not be changed."));
            }
            page.panelWanted = "";
        });
    }

    Timer {
        id: panelCheck
        interval: 400
        onTriggered: page.updatePanelOpacity("")
    }

    Component.onCompleted: {
        readDesktop();
        readLayout();
        updatePanelOpacity("");
    }

    onVisibleChanged: {
        if (visible) {
            readDesktop();
            readLayout();
            updatePanelOpacity("");
        }
    }

    Connections {
        target: Qt.application
        function onStateChanged(): void {
            if (Qt.application.state === Qt.ApplicationActive && page.visible) {
                page.readLayout();
            }
        }
    }

    Group {
        ListItem {
            title: i18n("Notification dots")
            subtitle: notifications.badgesInTaskManager ? i18nc("notification dots", "On") : i18nc("notification dots", "Off")
            chevron: true
            onClicked: page.app.openCategory("notifications", "", {})
        }

        ListItem {
            title: i18n("Add app icons to Home screen")
            subtitle: i18n("For new apps")
            checkable: true
            checked: String(addIcons.value) === "true"
            onToggled: on => addIcons.value = on ? "true" : "false"
        }
    }

    Group {
        title: i18n("Icons on the Home screen")
        visible: page.desktopFound

        SliderItem {
            title: i18n("Icon size")
            from: 0
            to: 6
            stepSize: 1
            value: page.iconSize
            formatValue: v => {
                const units = Kirigami.Units.iconSizes;
                const sizes = [units.smallMedium, units.medium, units.large, units.huge,
                               units.large * 2, units.enormous, units.enormous * 2];
                return i18n("%1 px", sizes[Math.round(v)]);
            }
            onMoved: value => {
                const size = Math.round(value);
                if (size !== page.iconSize) {
                    page.iconSize = size;
                    page.writeDesktop("iconSize", size);
                }
            }
        }

        ChoiceItem {
            title: i18n("Sort icons")
            options: [
                { value: -1, label: i18n("Manually") },
                { value: 0, label: i18n("By name") },
                { value: 1, label: i18n("By size") },
                { value: 6, label: i18n("By type") },
                { value: 2, label: i18n("By date") }
            ]
            currentValue: page.sortMode
            subtitle: {
                const option = options.find(o => o.value === currentValue);
                return option ? option.label : "";
            }
            onSelected: value => {
                page.sortMode = value;
                page.writeDesktop("sortMode", value);
            }
        }

        ListItem {
            title: i18n("Lock icons in place")
            subtitle: i18n("Icons can't be moved by dragging")
            checkable: true
            checked: page.locked
            onToggled: on => {
                page.locked = on;
                page.writeDesktop("locked", on);
            }
        }
    }

    Group {
        title: i18n("Panel")
        note: i18n("Applies to all panels. The shape and colour follow the system style.")

        ChoiceItem {
            title: i18n("Layout")
            enabled: page.layoutAvailable && !page.layoutBusy && !Appearance.busy
            options: [
                { value: "statusbar", label: i18n("Status bar at the top"), description: i18n("Time and quick settings at the top, apps open in the centre") },
                { value: "classic", label: i18n("Everything at the bottom"), description: i18n("Time and quick settings at the bottom right, the previous apps menu") }
            ]
            currentValue: page.layoutStyle
            subtitle: {
                if (page.layoutBusy) {
                    return i18n("Applying…");
                }
                const option = options.find(o => o.value === currentValue);
                return option ? option.label : "";
            }
            onSelected: value => page.changeLayout(["style", value])
        }

        ChoiceItem {
            title: i18n("Panel shape")
            enabled: page.layoutAvailable && !page.layoutBusy && !Appearance.busy
            options: [
                { value: "square", label: i18n("Square"), description: i18n("Edge to edge, without rounded corners") },
                { value: "round", label: i18n("Rounded"), description: i18n("Floating above the edge, with round ends") }
            ]
            currentValue: page.panelShape
            subtitle: {
                const option = options.find(o => o.value === currentValue);
                return option ? option.label : "";
            }
            onSelected: value => page.changeLayout(["panel", value])
        }

        ChoiceItem {
            title: i18n("Apps button")
            visible: page.layoutStyle === "classic"
            enabled: page.layoutAvailable && !page.layoutBusy && !Appearance.busy
            options: [
                { value: "square", label: i18n("Square") },
                { value: "round", label: i18n("Round") }
            ]
            currentValue: page.buttonShape
            subtitle: {
                const option = options.find(o => o.value === currentValue);
                return option ? option.label : "";
            }
            onSelected: value => page.changeLayout(["shape", value])
        }

        ListItem {
            title: i18n("Transparent panel")
            subtitle: page.panelBusy ? i18n("Applying…") : i18n("Let the wallpaper show through a softly tinted background")
            checkable: true
            checked: page.panelTranslucent
            enabled: page.panelAvailable && !page.panelBusy && !Appearance.busy
            onToggled: on => page.updatePanelOpacity(on ? "translucent" : "opaque")
        }
    }
}
