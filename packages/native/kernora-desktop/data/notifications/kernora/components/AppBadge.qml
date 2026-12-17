/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kernora.m3

Item {
    id: badge

    property ModelInterface modelInterface
    property QtObject appIcon: null

    readonly property string iconName: {
        const icon = modelInterface.iconName;
        if (icon.length === 0 || icon.startsWith("/") || icon.includes(":")) {
            return "";
        }
        return icon;
    }
    readonly property string appIconName: PixelGlyphs.appIcon(modelInterface.notifyRcName) || modelInterface.androidAppIcon
    readonly property bool system: appIconName === "" && PixelGlyphs.isSystem(modelInterface.notifyRcName)
    readonly property string pixelGlyph: PixelGlyphs.find(modelInterface.iconName, modelInterface.notifyRcName, String(modelInterface.applicationIconSource || ""))
    readonly property bool resolving: !system && appIcon !== null && !appIcon.ready
    readonly property bool headless: system || (appIcon !== null ? appIcon.headless : !themeIcon.valid)
    readonly property bool showsAppIcon: !system && appIcon !== null && appIcon.valid
    readonly property bool showsThemeIcon: !resolving && !headless && !showsAppIcon && themeIcon.valid
    readonly property bool showsPicture: !resolving && headless && iconName.length === 0 && picture.valid
    readonly property bool showsGlyph: !resolving && !showsAppIcon && !showsThemeIcon && !showsPicture

    Layout.alignment: Qt.AlignTop
    implicitWidth: 40
    implicitHeight: 40

    Kirigami.Icon {
        id: themeIcon
        anchors.centerIn: parent
        width: M3.classic ? parent.width : Math.round(parent.width * 48 / 44)
        height: width
        source: badge.modelInterface.applicationIconSource || ""
        visible: badge.showsThemeIcon
    }

    Picture {
        id: picture
        anchors.fill: parent
        radius: width / 2
        visible: badge.showsPicture
        source: badge.modelInterface.icon
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        visible: badge.showsGlyph
        color: M3.primary

        Kirigami.Icon {
            id: glyph
            anchors.centerIn: parent
            width: 24
            height: 24
            isMask: true
            visible: valid
            source: badge.pixelGlyph || badge.iconName || badge.modelInterface.applicationIconSource || PixelGlyphs.bell
            color: M3.surfaceContainerHigh
        }

        Kirigami.Icon {
            anchors.centerIn: parent
            width: 24
            height: 24
            isMask: true
            visible: !glyph.valid
            source: PixelGlyphs.bell
            color: M3.surfaceContainerHigh
        }
    }

    Component.onCompleted: {
        try {
            const icon = Qt.createQmlObject("import org.kernora.shell\nNotificationAppIcon { anchors.centerIn: parent }", badge, "NotificationAppIcon");
            icon.width = Qt.binding(() => M3.classic ? badge.width : Math.round(badge.width * 48 / 44));
            icon.height = Qt.binding(() => icon.width);
            icon.desktopEntry = Qt.binding(() => badge.modelInterface ? badge.modelInterface.desktopEntry : "");
            if ("iconName" in icon) {
                icon.iconName = Qt.binding(() => badge.appIconName);
            }
            icon.visible = Qt.binding(() => !badge.system);
            appIcon = icon;
        } catch (error) {
            appIcon = null;
        }
    }
}
