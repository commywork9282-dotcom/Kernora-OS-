/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.system
import "m3"

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    readonly property real size: {
        const value = parseFloat(String(entry.value).split(",")[1]);
        return isNaN(value) ? 10.5 : value;
    }
    readonly property int step: {
        const scale = size / 10.5;
        const next = M3.fontScales.findIndex((value, index) => index > 0 && scale < (M3.fontScales[index - 1] + value) / 2);
        return next < 0 ? M3.fontScales.length - 1 : next - 1;
    }
    property bool waiting: false

    title: i18nc("@title", "Font Size")
    titleScale: M3.fontScales[slider.value]
    bodyMargin: 24
    footGap: 32
    confirmEnabled: !waiting

    function description(size: real, weight: int): string {
        const family = String(entry.value).split(",")[0] || "Google Sans Flex";
        return family + "," + size + ",-1,5," + weight + ",0,0,0,0,0,0,0,0,0,0,1";
    }

    function apply(index: int): void {
        const size = Math.round(105 * M3.fontScales[index]) / 10;
        if (size === page.size) {
            waiting = false;
            return;
        }
        Config.write("kdeglobals", "General", "font", description(size, 400), true);
        Config.write("kdeglobals", "General", "menuFont", description(size, 400), true);
        Config.write("kdeglobals", "General", "toolBarFont", description(Math.round(size * 60 / 7) / 10, 400), true);
        Config.write("kdeglobals", "General", "smallestReadableFont", description(Math.round(size * 60 / 7) / 10, 400), true);
        Config.write("kdeglobals", "WM", "activeFont", description(size, 500), true);
        DBus.emitSignal("session", "/KDEPlatformTheme", "org.kde.KDEPlatformTheme", "refreshFonts", []);
        DBus.call("session", "org.kde.KWin", "/KWin", "org.kde.KWin", "reconfigure", [], null);
        settle.changed = Date.now();
        waiting = false;
    }

    ConfigEntry {
        id: entry
        file: "kdeglobals"
        group: "General"
        key: "font"
        defaultValue: "Google Sans Flex,10.5,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
    }

    Timer {
        id: settle
        property int wanted: 0
        property real changed: 0
        onTriggered: page.apply(wanted)
    }

    onStepChanged: {
        if (!waiting && !slider.pressed) {
            slider.value = step;
        }
    }

    DialogSteps {
        id: slider
        width: parent.width
        text: i18n("Font size")
        lessText: i18n("Make smaller")
        moreText: i18n("Make larger")
        last: M3.fontScales.length - 1
        describe: step => i18nc("font size", "%1%", Math.round(100 * M3.fontScales[step]))
        Component.onCompleted: value = page.step
        onFinished: (step, byButton) => {
            if (step === page.step && !page.waiting) {
                return;
            }
            page.waiting = true;
            settle.wanted = step;
            settle.interval = (byButton ? 300 : 100) + (Date.now() - settle.changed < 800 ? 800 : 0);
            settle.restart();
        }
    }
}
