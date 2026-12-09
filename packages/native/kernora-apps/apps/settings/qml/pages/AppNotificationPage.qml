/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.notificationmanager as NotificationManager
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    property string entry
    property string service

    title: i18n("Notifications")

    NotificationManager.Settings {
        id: settings
        live: true
        onSettingsChanged: page.revision += 1
    }

    property int revision: 0

    readonly property var info: entry.length > 0 ? Process.application(entry) : ({})
    readonly property string appName: info.name || service || entry
    readonly property string appIcon: info.icon || "preferences-desktop-notification"

    readonly property int allFlags: NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory | NotificationManager.Settings.ShowBadges

    readonly property int behavior: {
        page.revision;
        if (entry.length > 0) {
            return settings.applicationBehavior(entry);
        }
        return service.length > 0 ? settings.serviceBehavior(service) : 0;
    }

    readonly property bool allowed: (behavior & (NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory)) !== 0

    function has(flag: int): bool {
        return (behavior & flag) !== 0;
    }

    function write(value: int): void {
        if (entry.length > 0) {
            settings.setApplicationBehavior(entry, value);
        } else if (service.length > 0) {
            settings.setServiceBehavior(service, value);
        } else {
            return;
        }
        settings.save();
        revision += 1;
    }

    function setFlag(flag: int, on: bool): void {
        write(on ? (behavior | flag) : (behavior & ~flag));
    }

    Component.onCompleted: {
        if (entry.length > 0 && settings.knownApplications.indexOf(entry) < 0) {
            settings.registerKnownApplication(entry);
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 0

        AppIcon {
            Layout.alignment: Qt.AlignHCenter
            size: 72
            name: page.appIcon
        }

        MText {
            Layout.fillWidth: true
            Layout.topMargin: 16
            role: "titleLargeEmphasized"
            text: page.appName
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
    }

    HeroSwitch {
        width: parent.width
        title: i18n("All %1 notifications", page.appName)
        checked: page.allowed
        onToggled: on => page.write(on ? (page.behavior | page.allFlags) : (page.behavior & ~page.allFlags))
    }

    MText {
        x: 16
        width: parent.width - 32
        visible: !page.allowed
        role: "bodyLarge"
        text: i18n("You haven't allowed notifications from this app")
        wrapMode: Text.Wrap
    }

    Group {
        visible: page.allowed

        ListItem {
            title: i18n("Allow interruptions")
            subtitle: i18n("Let the app make sound, vibrate, and/or pop notifications on screen")
            maximumSubtitleLines: 3
            checkable: true
            checked: page.has(NotificationManager.Settings.ShowPopups)
            onToggled: on => page.setFlag(NotificationManager.Settings.ShowPopups, on)
        }
        ListItem {
            title: i18n("Override Do Not Disturb")
            subtitle: i18n("Let these notifications continue to interrupt when Do Not Disturb is on")
            maximumSubtitleLines: 3
            checkable: true
            enabled: page.has(NotificationManager.Settings.ShowPopups)
            checked: page.has(NotificationManager.Settings.ShowPopupsInDndMode)
            onToggled: on => page.setFlag(NotificationManager.Settings.ShowPopupsInDndMode, on)
        }
    }

    Group {
        visible: page.allowed
        title: i18n("App settings")

        ListItem {
            title: i18n("Allow notification dot")
            icon: "notification-active"
            iconStyle: "plain"
            checkable: true
            checked: page.has(NotificationManager.Settings.ShowBadges)
            onToggled: on => page.setFlag(NotificationManager.Settings.ShowBadges, on)
        }
    }
}
