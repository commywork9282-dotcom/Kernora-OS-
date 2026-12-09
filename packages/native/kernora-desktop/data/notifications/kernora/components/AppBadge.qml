/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

Item {
    id: badge

    property ModelInterface modelInterface
    property QtObject appIcon: null

    readonly property bool critical: modelInterface.urgency === NotificationManager.Notifications.CriticalUrgency
    readonly property string iconName: {
        const icon = modelInterface.iconName;
        if (icon.length === 0 || icon.startsWith("/") || icon.includes(":")) {
            return "";
        }
        return icon;
    }
    readonly property bool resolving: appIcon !== null && !appIcon.ready
    readonly property bool headless: appIcon !== null ? appIcon.headless : !themeIcon.valid
    readonly property bool showsAppIcon: appIcon !== null && appIcon.valid
    readonly property bool showsThemeIcon: !resolving && !headless && !showsAppIcon && themeIcon.valid
    readonly property bool showsPicture: !resolving && headless && iconName.length === 0 && picture.valid
    readonly property bool showsGlyph: !resolving && !showsAppIcon && !showsThemeIcon && !showsPicture

    Layout.alignment: Qt.AlignTop
    implicitWidth: 40
    implicitHeight: 40

    Kirigami.Icon {
        id: themeIcon
        anchors.fill: parent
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
        color: badge.critical ? M3.error : M3.primary

        Kirigami.Icon {
            anchors.centerIn: parent
            width: 24
            height: 24
            isMask: true
            source: badge.iconName || badge.modelInterface.applicationIconSource || "notifications"
            color: M3.surfaceContainerHigh
        }
    }

    Component.onCompleted: {
        try {
            const icon = Qt.createQmlObject("import org.kernora.shell\nNotificationAppIcon { anchors.fill: parent }", badge, "NotificationAppIcon");
            icon.desktopEntry = Qt.binding(() => badge.modelInterface ? badge.modelInterface.desktopEntry : "");
            appIcon = icon;
        } catch (error) {
            appIcon = null;
        }
    }
}
