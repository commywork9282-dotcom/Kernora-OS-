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

    title: i18n("App notifications")
    subtitle: i18n("Apps are listed after they have sent a notification.")

    NotificationManager.Settings {
        id: settings
        live: true
        onSettingsChanged: page.revision += 1
    }

    property int revision: 0

    readonly property var apps: {
        const result = [];
        for (const entry of settings.knownApplications) {
            const info = Process.application(entry);
            if (info.name) {
                result.push({ entry: entry, name: info.name, icon: info.icon });
            }
        }
        return result.sort((a, b) => a.name.localeCompare(b.name));
    }

    readonly property int allFlags: NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory | NotificationManager.Settings.ShowBadges

    function allowed(entry: string): bool {
        page.revision;
        return (settings.applicationBehavior(entry) & (NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory)) !== 0;
    }

    function setAllowed(entry: string, on: bool): void {
        const behavior = settings.applicationBehavior(entry);
        settings.setApplicationBehavior(entry, on ? (behavior | allFlags) : (behavior & ~allFlags));
        settings.save();
        revision += 1;
    }

    EmptyState {
        visible: page.apps.length === 0
        icon: "notifications"
        title: i18n("No apps yet")
        text: i18n("When an app sends a notification, you can choose here how it may notify you.")
    }

    Group {
        visible: page.apps.length > 0

        Repeater {
            model: page.apps
            delegate: ListItem {
                id: appRow
                required property var modelData
                title: modelData.name
                leading: Component {
                    AppIcon {
                        name: appRow.modelData.icon
                    }
                }
                trailing: Component {
                    Row {
                        spacing: 16

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 1
                            height: 32
                            color: M3.outlineVariant
                        }

                        MSwitch {
                            anchors.verticalCenter: parent.verticalCenter
                            Binding on checked {
                                value: page.allowed(appRow.modelData.entry)
                            }
                            onToggled: page.setAllowed(appRow.modelData.entry, checked)
                        }
                    }
                }
                onClicked: page.open("AppNotificationPage.qml", { entry: modelData.entry })
            }
        }
    }
}
