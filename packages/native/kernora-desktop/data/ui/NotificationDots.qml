/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2017 The Android Open Source Project
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import org.kde.notificationmanager as NotificationManager
import org.kernora.system

Item {
    id: root

    property var apps: ({})
    readonly property string shape: String(shapeEntry.value)

    function entryOf(url: string): string {
        const name = String(url).split("/").pop().replace(/^applications:/, "");
        return name.endsWith(".desktop") ? decodeURIComponent(name.slice(0, -8)) : "";
    }

    function count(entry: string): int {
        return entry !== "" && apps[entry] ? apps[entry] : 0;
    }

    function has(entry: string): bool {
        return count(entry) > 0;
    }

    function label(entry: string, name: string): string {
        const n = count(entry);
        return n > 0 ? i18ndp("kernora-ui", "%2 has %1 notification", "%2 has %1 notifications", n, name) : name;
    }

    function refresh(): void {
        const found = {};
        if (settings.badgesInTaskManager) {
            for (let i = 0; i < feed.rowCount(); ++i) {
                const index = feed.index(i, 0);
                const entry = feed.data(index, NotificationManager.Notifications.DesktopEntryRole);
                if (!entry) {
                    continue;
                }
                if (!feed.data(index, NotificationManager.Notifications.SummaryRole)
                        && !feed.data(index, NotificationManager.Notifications.BodyRole)) {
                    continue;
                }
                if (found[entry] === undefined) {
                    found[entry] = (settings.applicationBehavior(entry) & NotificationManager.Settings.ShowBadges) !== 0 ? 0 : -1;
                }
                if (found[entry] >= 0) {
                    ++found[entry];
                }
            }
        }
        for (const entry in found) {
            if (found[entry] <= 0) {
                delete found[entry];
            }
        }
        apps = found;
    }

    visible: false

    Component.onCompleted: refresh()

    ConfigEntry {
        id: shapeEntry
        file: "kernorarc"
        group: "Icons"
        key: "shape"
        defaultValue: "circle"
    }

    NotificationManager.Settings {
        id: settings
        live: true
        onSettingsChanged: Qt.callLater(root.refresh)
    }

    NotificationManager.Notifications {
        id: feed
        showExpired: true
        showDismissed: true
        showJobs: settings.jobsInNotifications
        groupMode: NotificationManager.Notifications.GroupDisabled
        blacklistedDesktopEntries: settings.historyBlacklistedApplications
        urgencies: NotificationManager.Notifications.LowUrgency
                   | NotificationManager.Notifications.NormalUrgency
                   | NotificationManager.Notifications.CriticalUrgency
        onCountChanged: Qt.callLater(root.refresh)
        onDataChanged: Qt.callLater(root.refresh)
        onModelReset: Qt.callLater(root.refresh)
    }
}
