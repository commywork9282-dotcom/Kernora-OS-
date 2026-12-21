/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick 2.8
import QtQml 2.15
import QtQuick.Window

import org.kde.plasma.plasmoid 2.0
import org.kde.plasma.core as PlasmaCore
import org.kde.kquickcontrolsaddons 2.0
import org.kde.kirigami 2.20 as Kirigami

import org.kde.coreaddons 1.0 as KCoreAddons
import org.kde.kcmutils as KCMUtils
import org.kde.config as KConfig

import org.kde.notificationmanager as NotificationManager
import org.kde.plasma.workspace.dbus as DBus

import org.kde.plasma.private.notifications 2.0 as Notifications

import org.kernora.bartint

import "kernora" as Kernora
import "kernora/global"

PlasmoidItem {
    id: root

    property alias clearHistoryAction: clearHistory

    readonly property int unreadCount: Math.min(99, historyModel.unreadNotificationsCount)

    readonly property bool inhibitedOrBroken: Globals.inhibited || !NotificationManager.Server.valid

    readonly property bool inPanel: (Plasmoid.location === PlasmaCore.Types.TopEdge
        || Plasmoid.location === PlasmaCore.Types.RightEdge
        || Plasmoid.location === PlasmaCore.Types.BottomEdge
        || Plasmoid.location === PlasmaCore.Types.LeftEdge)

    readonly property int effectiveStatus: historyModel.activeJobsCount > 0 || silentModel.activeJobsCount > 0
                     || historyModel.unreadNotificationsCount > 0
                     || Globals.inhibited ? PlasmaCore.Types.ActiveStatus
                                          : PlasmaCore.Types.PassiveStatus
    onEffectiveStatusChanged: {
        const status = effectiveStatus;
        if (status === PlasmaCore.Types.PassiveStatus) {
            Qt.callLater(function() {
                Plasmoid.status = status;
            });
        } else {
            Plasmoid.status = status;
        }
    }

    Plasmoid.status: effectiveStatus

    toolTipMainText: ""
    toolTipSubText: ""

    Plasmoid.icon: {
        let iconName;
        if (root.inhibitedOrBroken) {
            iconName = "notifications-disabled";
        } else if (root.unreadCount > 0) {
            iconName = "notification-active";
        } else {
            iconName = "notification-inactive"
        }

        if (inPanel) {
            return symbolicizeIconName(iconName);
        }

        return iconName;
    }

    switchWidth: Kirigami.Units.gridUnit * 14
    switchHeight: Plasmoid.formFactor === PlasmaCore.Types.Vertical ? 1 : Kirigami.Units.gridUnit * 10

    readonly property string screenName: root.Screen.name
    readonly property bool phone: Plasmoid.location === PlasmaCore.Types.TopEdge && ShadeState.screens.includes(screenName)
    readonly property bool shadeShown: phone ? ShadeState.shown && ShadeState.screen === screenName : root.expanded
    readonly property bool shadeOpening: phone ? ShadeState.opening && ShadeState.screen === screenName && !ShadeState.quick : root.expanded
    readonly property bool shadeCovering: phone && ShadeState.opening && ShadeState.screen === screenName
    property Item guest: null
    property string guestScreen: ""

    function openShade() {
        if (phone) {
            ShadeState.requestOpen(screenName);
        } else {
            root.expanded = true;
        }
    }

    function closeShade() {
        if (phone) {
            ShadeState.requestClose();
        } else {
            root.expanded = false;
        }
    }

    function hostGuest() {
        if (guest && (!phone || guestScreen !== screenName)) {
            ShadeState.provide(guestScreen, null);
            guest.destroy();
            guest = null;
        }
        if (phone && !guest) {
            guestScreen = screenName;
            guest = shadeGuest.createObject(root);
            ShadeState.provide(screenName, guest);
        }
    }

    onPhoneChanged: Qt.callLater(hostGuest)
    onScreenNameChanged: Qt.callLater(hostGuest)

    Component {
        id: shadeGuest
        Kernora.FullRepresentation {
            inShade: true
        }
    }

    onShadeShownChanged: {
        if (!shadeShown) {
            historyModel.lastRead = undefined;
            historyModel.collapseAllGroups();
        }
    }

    onExpandedChanged: expanded => {
        if (expanded && phone) {
            root.expanded = false;
            ShadeState.requestToggle(screenName);
        }
    }

    compactRepresentation: Kernora.CompactRepresentation {
        activeCount: Globals.popupNotificationsModel.activeNotificationsCount
        unreadCount: root.unreadCount

        jobsCount: historyModel.activeJobsCount
        jobsPercentage: historyModel.jobsPercentage

        inhibited: root.inhibitedOrBroken
        broken: !NotificationManager.Server.valid
    }

    fullRepresentation: Kernora.FullRepresentation {
    }

    NotificationManager.Settings {
        id: notificationSettings
        onSettingsChanged: lockPublish.restart()
    }

    Connections {
        target: ShadeState
        function onToggleRequested(screen) {
            if (root.inPanel && !root.phone && screen === root.screenName) {
                root.expanded = !root.expanded;
            }
        }
    }

    NotificationManager.Notifications {
        id: historyModel
        showExpired: true
        showDismissed: true
        showJobs: notificationSettings.jobsInNotifications && Plasmoid.location !== PlasmaCore.Types.TopEdge
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupApplicationsFlat
        groupLimit: 5
        blacklistedDesktopEntries: Array.from(notificationSettings.historyBlacklistedApplications).concat(Array.from(notificationSettings.popupBlacklistedApplications))
        blacklistedNotifyRcNames: Array.from(notificationSettings.historyBlacklistedServices).concat(Array.from(notificationSettings.popupBlacklistedServices))
        urgencies: {
            var urgencies = NotificationManager.Notifications.CriticalUrgency
                          | NotificationManager.Notifications.NormalUrgency;
            if (notificationSettings.lowPriorityHistory && Plasmoid.location !== PlasmaCore.Types.TopEdge) {
                urgencies |= NotificationManager.Notifications.LowUrgency;
            }
            return urgencies;
        }

        onCountChanged: {
            if (count === 0 && !root.phone) {
                closePlasmoid();
            }
        }
        onRowsInserted: root.historyRows = rowCount()
        onRowsRemoved: root.historyRows = rowCount()
        onModelReset: root.historyRows = rowCount()
        onLayoutChanged: root.historyRows = rowCount()
        Component.onCompleted: root.historyRows = rowCount()
    }

    NotificationManager.Notifications {
        id: lockModel
        showExpired: true
        showDismissed: true
        showJobs: false
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupDisabled
        limit: 30
        blacklistedDesktopEntries: notificationSettings.historyBlacklistedApplications
        blacklistedNotifyRcNames: notificationSettings.historyBlacklistedServices
        urgencies: NotificationManager.Notifications.CriticalUrgency
                   | NotificationManager.Notifications.NormalUrgency
                   | NotificationManager.Notifications.LowUrgency
        onCountChanged: lockPublish.restart()
        onDataChanged: lockPublish.restart()
        onModelReset: lockPublish.restart()
    }

    property string lockPublished: ""

    Timer {
        id: lockPublish
        interval: 400
        running: true
        onTriggered: {
            const rows = [];
            for (let i = 0; i < lockModel.count; ++i) {
                const index = lockModel.index(i, 0);
                const value = role => lockModel.data(index, role);
                rows.push({
                    id: value(NotificationManager.Notifications.IdRole),
                    app: value(NotificationManager.Notifications.ApplicationNameRole) || "",
                    icon: value(NotificationManager.Notifications.ApplicationIconNameRole) || value(NotificationManager.Notifications.IconNameRole) || "",
                    summary: String(value(NotificationManager.Notifications.SummaryRole) || ""),
                    body: String(value(NotificationManager.Notifications.BodyRole) || "").replace(/<[^>]*>/g, "").replace(/&amp;/g, "&").replace(/&lt;/g, "<").replace(/&gt;/g, ">"),
                    time: new Date(value(NotificationManager.Notifications.CreatedRole)).getTime() || 0,
                    silent: value(NotificationManager.Notifications.UrgencyRole) === NotificationManager.Notifications.LowUrgency
                            || notificationSettings.popupBlacklistedApplications.includes(value(NotificationManager.Notifications.DesktopEntryRole) || "")
                            || notificationSettings.popupBlacklistedServices.includes(value(NotificationManager.Notifications.NotifyRcNameRole) || ""),
                    read: value(NotificationManager.Notifications.ReadRole) === true
                });
            }
            const json = JSON.stringify(rows);
            if (json === root.lockPublished) {
                return;
            }
            root.lockPublished = json;
            DBus.SessionBus.asyncCall({
                service: "org.kernora.LockScreen",
                path: "/LockScreen",
                iface: "org.kernora.LockScreen",
                member: "SetNotifications",
                arguments: [new DBus.string(json)],
                signature: "(s)"
            });
        }
    }

    DBus.DBusServiceWatcher {
        busType: DBus.BusType.Session
        watchedService: "org.kernora.LockScreen"
        onRegisteredChanged: {
            root.lockPublished = "";
            lockPublish.restart();
        }
    }

    NotificationManager.Notifications {
        id: silentModel
        showExpired: true
        showDismissed: true
        showJobs: notificationSettings.jobsInNotifications && Plasmoid.location === PlasmaCore.Types.TopEdge
        showNotifications: Plasmoid.location === PlasmaCore.Types.TopEdge
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupDisabled
        blacklistedDesktopEntries: notificationSettings.historyBlacklistedApplications
        blacklistedNotifyRcNames: notificationSettings.historyBlacklistedServices
        whitelistedDesktopEntries: notificationSettings.popupBlacklistedApplications
        whitelistedNotifyRcNames: notificationSettings.popupBlacklistedServices
        urgencies: NotificationManager.Notifications.LowUrgency
        onCountChanged: root.silentRows = rowCount()
        onRowsInserted: root.silentRows = rowCount()
        onRowsRemoved: root.silentRows = rowCount()
        onModelReset: root.silentRows = rowCount()
        onLayoutChanged: root.silentRows = rowCount()
        Component.onCompleted: root.silentRows = rowCount()
    }

    property int historyRows: 0
    property int silentRows: 0

    Notifications.JobAggregator {
        id: jobAggregator
        sourceModel: NotificationManager.Notifications {
            id: jobAggregatorModel
            showExpired: historyModel.showExpired
            showDismissed: historyModel.showDismissed
            showJobs: historyModel.showJobs
            showNotifications: false
            blacklistedDesktopEntries: notificationSettings.historyBlacklistedApplications
            blacklistedNotifyRcNames: notificationSettings.historyBlacklistedServices
            urgencies: historyModel.urgencies
        }
    }

    readonly property bool hasClearable: {
        historyModel.activeJobsCount;
        silentModel.activeJobsCount;
        return clearableIn(historyModel, root.historyRows) || clearableIn(silentModel, root.silentRows);
    }

    function ongoingAt(model, index) {
        return String(model.data(index, NotificationManager.Notifications.CategoryRole) || "").startsWith("x-kernora.timer.");
    }

    function clearableIn(model, count) {
        for (let row = 0; row < count; ++row) {
            const index = model.index(row, 0);
            if (model.data(index, NotificationManager.Notifications.ClosableRole) && !ongoingAt(model, index)) {
                return true;
            }
        }
        return false;
    }

    function closeClearable(model) {
        const rows = [];
        for (let row = 0; row < model.count; ++row) {
            const index = model.index(row, 0);
            if (!model.data(index, NotificationManager.Notifications.IsInGroupRole) && model.data(index, NotificationManager.Notifications.ClosableRole) && !ongoingAt(model, index)) {
                rows.push(model.makePersistentModelIndex(index));
            }
        }
        for (const persistent of rows) {
            if (persistent.valid) {
                model.close(model.index(persistent.row, 0));
            }
        }
    }

    function clearAllNotifications() {
        closeClearable(silentModel);
        closeClearable(historyModel);
    }

    function closePlasmoid() {
        if (root.hideOnWindowDeactivate && !(root.width > root.switchWidth && root.height > root.switchHeight)) {
            root.expanded = false;
        }
    }

    function action_configure() {
        KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
    }

    function symbolicizeIconName(iconName) {
        const symbolicSuffix = "-symbolic";
        if (iconName.endsWith(symbolicSuffix)) {
            return iconName;
        }

        return iconName + symbolicSuffix;
    }

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            id: clearHistory
            text: i18n("Clear All Notifications")
            icon.name: "edit-clear-history"
            visible: root.hasClearable
            onTriggered: root.clearAllNotifications()
        }
    ]

    PlasmaCore.Action {
        id: configureAction
        text: i18n("&Configure Event Notifications and Actions…")
        icon.name: "configure"
        visible: KConfig.KAuthorized.authorizeControlModule("kcm_notifications");
        onTriggered: KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
    }

    Component.onCompleted: {
        Globals.adopt(root);
        hostGuest();

        Plasmoid.setInternalAction("configure", configureAction)
    }
    Component.onDestruction: {
        if (guest) {
            ShadeState.provide(guestScreen, null);
        }
        Globals.forget(root);
    }
}
