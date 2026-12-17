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

    readonly property var sizes: [9.5, 10.5, 12, 13.5, 15]
    readonly property real size: {
        const value = parseFloat(String(entry.value).split(",")[1]);
        return isNaN(value) ? 10.5 : value;
    }
    readonly property int step: sizes.reduce((best, value, index) => Math.abs(value - size) < Math.abs(sizes[best] - size) ? index : best, 0)

    title: i18n("Font size")
    bodyMargin: 24
    bodyGap: 24

    function description(size: real, weight: int): string {
        const family = String(entry.value).split(",")[0] || "Google Sans Flex";
        return family + "," + size + ",-1,5," + weight + ",0,0,0,0,0,0,0,0,0,0,1";
    }

    function apply(index: int): void {
        const size = sizes[Math.max(0, Math.min(sizes.length - 1, index))];
        if (size === page.size) {
            return;
        }
        Config.write("kdeglobals", "General", "font", description(size, 400), true);
        Config.write("kdeglobals", "General", "menuFont", description(size, 400), true);
        Config.write("kdeglobals", "General", "toolBarFont", description(size - 1.5, 400), true);
        Config.write("kdeglobals", "General", "smallestReadableFont", description(size - 1.5, 400), true);
        Config.write("kdeglobals", "WM", "activeFont", description(size, 500), true);
        DBus.emitSignal("session", "/KGlobalSettings", "org.kde.KGlobalSettings", "notifyChange",
                        [{ type: "i", value: 1 }, { type: "i", value: 0 }]);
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
        interval: 400
        onTriggered: page.apply(wanted)
    }

    Row {
        width: parent.width
        spacing: 8

        MIconButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: "list-remove"
            text: i18n("Make smaller")
            enabled: page.step > 0
            onClicked: page.apply(page.step - 1)
        }
        MSlider {
            width: parent.width - 2 * 48
            anchors.verticalCenter: parent.verticalCenter
            trackHeight: 16
            text: i18n("Font size")
            from: 0
            to: page.sizes.length - 1
            stepSize: 1
            value: page.step
            formatValue: value => Math.round(100 * page.sizes[Math.round(value)] / 10.5) + "%"
            onMoved: value => {
                settle.wanted = Math.round(value);
                settle.restart();
            }
        }
        MIconButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: "list-add"
            text: i18n("Make larger")
            enabled: page.step < page.sizes.length - 1
            onClicked: page.apply(page.step + 1)
        }
    }
}
