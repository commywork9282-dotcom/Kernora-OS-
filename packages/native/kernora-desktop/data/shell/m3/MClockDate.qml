/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Item {
    id: root

    property date now: new Date()
    property var weather: null
    property bool stacked: false
    property color ink: "white"
    property real factor: 1

    readonly property string dateText: {
        const locale = Qt.locale();
        const text = locale.toString(now, locale.name === "en_US" ? "ddd, MMM d" : "ddd, d MMM");
        return text.charAt(0).toUpperCase() + text.slice(1);
    }
    readonly property bool hasWeather: weather !== null && weather !== undefined
    readonly property string degrees: hasWeather
        ? weather.degrees + (Qt.locale().measurementSystem === Locale.ImperialUSSystem ? "F" : "C") : ""
    readonly property int textSize: Math.max(1, Math.round(16 * factor))
    readonly property int iconSize: Math.max(1, Math.round(18 * factor))
    readonly property int gap: Math.round(8 * factor)

    implicitWidth: stacked ? Math.max(date.implicitWidth, sky.implicitWidth)
                           : date.implicitWidth + (hasWeather ? Math.round(9 * factor) + sky.implicitWidth : 0)
    implicitHeight: stacked ? date.implicitHeight + (hasWeather ? sky.implicitHeight : 0) : date.implicitHeight

    Text {
        id: date
        text: root.dateText
        color: root.ink
        font.family: M3.typeface
        font.pixelSize: root.textSize
        font.weight: Font.Medium
        renderType: Text.QtRendering
    }

    Row {
        id: sky
        x: root.stacked ? 0 : date.implicitWidth + Math.round(9 * root.factor)
        y: root.stacked ? date.implicitHeight : (date.implicitHeight - height) / 2
        spacing: root.gap
        visible: root.hasWeather

        MIcon {
            anchors.verticalCenter: parent.verticalCenter
            size: root.iconSize
            source: root.hasWeather ? root.weather.icon : ""
            color: root.ink
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.degrees
            color: root.ink
            font.family: M3.typeface
            font.pixelSize: root.textSize
            font.weight: Font.Medium
            renderType: Text.QtRendering
        }
    }
}
