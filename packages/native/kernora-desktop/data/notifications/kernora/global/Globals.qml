/*
    SPDX-FileCopyrightText: 2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

pragma Singleton
import QtQuick 2.8
import QtQuick.Window 2.12
import QtQuick.Layouts 1.1
import QtQml 2.15

import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasma5support 2.0 as P5Support
import org.kde.kquickcontrolsaddons 2.0
import org.kde.kirigami 2.11 as Kirigami
import org.kde.kcmutils as KCMUtils

import org.kde.notificationmanager as NotificationManager
import org.kde.taskmanager 0.1 as TaskManager

import org.kde.plasma.private.notifications 2.0 as Notifications

import ".."

QtObject {
    id: globals

    signal timeChanged

    property bool inhibited: false

    onInhibitedChanged: {
        if (!inhibited) {
            popupNotificationsModel.showInhibitionSummary();
        }

        var pa = pulseAudio.item;
        if (!pa) {
            return;
        }

        var stream = pa.notificationStream;
        if (!stream) {
            return;
        }

        if (inhibited) {
            if (!stream.muted) {
                notificationSettings.notificationSoundsInhibited = true;
                stream.mute();
            }
        } else {
            if (notificationSettings.notificationSoundsInhibited) {
                stream.unmute();
            }
            notificationSettings.notificationSoundsInhibited = false;
        }
        notificationSettings.save();
    }

    property var plasmoidItem: null
    property var plasmoid: null

    property var plasmoidItems: []

    readonly property rect screenRect: {
        if (!plasmoid) {
            return Qt.rect(0, 0, -1, -1);
        }

        const containment = plasmoid.containment;
        let rect = Qt.rect(containment.screenGeometry.x + containment.availableScreenRect.x,
                           containment.screenGeometry.y + containment.availableScreenRect.y,
                           containment.availableScreenRect.width,
                           containment.availableScreenRect.height);

        if (visualParent && notificationSettings.popupPosition === NotificationManager.Settings.CloseToWidget
            && plasmoid.formFactor === PlasmaCore.Types.Horizontal) {
            const visualParentWindow = visualParent.Window.window;
            if (visualParentWindow) {
                const left = Math.max(rect.left, visualParentWindow.x);
                const right = Math.min(rect.right, visualParentWindow.x + visualParentWindow.width);
                rect = Qt.rect(left, rect.y, right - left, rect.height);
            }
        }

        return rect;
    }

    readonly property Item visualParent: {
        if (!plasmoidItem) {
            return null;
        }
        return (plasmoid && plasmoid.systemTrayRepresentation)
            || plasmoidItem.compactRepresentationItem
            || plasmoidItem.fullRepresentationItem;
    }

    readonly property bool shadeOpen: plasmoidItem ? plasmoidItem.expanded : false

    property int popupWidth: 360
    property QtObject activeGuts: null

    readonly property var headsUpScreen: {
        const window = visualParent ? visualParent.Window.window : null;
        return window && window.screen ? window.screen : Qt.application.screens[0];
    }

    property HeadsUpWindow headsUp: HeadsUpWindow {
        screen: globals.headsUpScreen
        shadeOpen: globals.shadeOpen
        statusBarHeight: globals.plasmoid && globals.plasmoid.containment ? Math.max(0, globals.plasmoid.containment.availableScreenRect.y) : 0
        onExpandShade: {
            if (globals.plasmoidItem) {
                globals.plasmoidItem.expanded = true;
            }
        }
    }

    property BlockerDialog blocker: BlockerDialog {
        screen: globals.headsUpScreen
        settings: globals.notificationSettings
        bottomInset: {
            const containment = globals.plasmoid ? globals.plasmoid.containment : null;
            if (!containment) {
                return 0;
            }
            const rect = containment.availableScreenRect;
            return Math.max(0, containment.screenGeometry.height - rect.y - rect.height);
        }
    }

    function showBlocker(guts) {
        blocker.present(guts);
    }

    Component.onCompleted: checkInhibition()

    function adopt(plasmoid) {
        globals.plasmoidItems.push(plasmoid);
        ratePlasmoids();
    }

    function forget(plasmoid) {
        globals.plasmoidItems = globals.plasmoidItems.filter(p => p !== plasmoid);
        ratePlasmoids();
    }

    function ratePlasmoids() {
        var plasmoidScore = function(plasmoidItem) {
            if (!plasmoidItem || plasmoidItem.plasmoid) {
                return 0;
            }

            const plasmoid = plasmoidItem.plasmoid;
            var score = 0;

            switch (plasmoid.location) {
            case PlasmaCore.Types.LeftEdge:
                score += 1;
                break;
            case PlasmaCore.Types.RightEdge:
                score += 2;
                break;
            case PlasmaCore.Types.TopEdge:
                score += 3;
                break;
            case PlasmaCore.Types.BottomEdge:
                score += 4;
            }

            if (!plasmoidItem.expanded) {
                ++score;
            }

            if (plasmoid && plasmoid.containment.screen === 0) {
                ++score;
            }

            return score;
        }

        var newPlasmoidItems = plasmoidItems;
        newPlasmoidItems.sort(function (a, b) {
            var scoreA = plasmoidScore(a);
            var scoreB = plasmoidScore(b);
            if (scoreA < scoreB) {
                return 1;
            } else if (scoreA > scoreB) {
                return -1;
            } else {
                return 0;
            }
        });
        globals.plasmoidItems = newPlasmoidItems;
        globals.plasmoidItem = newPlasmoidItems[0];
        globals.plasmoid = globals.plasmoidItem.plasmoid;
    }

    function configureApp(desktopEntry, notifyRcName) {
        if (desktopEntry) {
            KCMUtils.KCMLauncher.openSystemSettings("app-notifications:" + desktopEntry);
        } else if (notifyRcName) {
            KCMUtils.KCMLauncher.openSystemSettings("service-notifications:" + notifyRcName);
        } else {
            KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
        }
        if (plasmoidItem) {
            plasmoidItem.expanded = false;
        }
    }

    function checkInhibition() {
        globals.inhibited = Qt.binding(function() {
            var inhibited = false;

            if (!NotificationManager.Server.valid) {
                return false;
            }

            var inhibitedUntil = notificationSettings.notificationsInhibitedUntil;
            if (!isNaN(inhibitedUntil.getTime())) {
                inhibited |= (Date.now() < inhibitedUntil.getTime());
            }

            if (notificationSettings.notificationsInhibitedByApplication) {
                inhibited |= true;
            }

            if (notificationSettings.inhibitNotificationsWhenScreensMirrored) {
                inhibited |= notificationSettings.screensMirrored;
            }

            return inhibited;
        });
    }

    function revokeInhibitions() {
        notificationSettings.notificationsInhibitedUntil = undefined;
        notificationSettings.revokeApplicationInhibitions();
        notificationSettings.screensMirrored = false;

        notificationSettings.save();
    }

    property QtObject popupNotificationsModel: NotificationManager.Notifications {
        limit: plasmoid ? (Math.ceil(globals.screenRect.height / (Kirigami.Units.gridUnit * 4))) : 0
        showExpired: false
        showDismissed: false
        showAddedDuringInhibition: false
        blacklistedDesktopEntries: notificationSettings.popupBlacklistedApplications
        blacklistedNotifyRcNames: notificationSettings.popupBlacklistedServices
        whitelistedDesktopEntries: globals.inhibited ? notificationSettings.doNotDisturbPopupWhitelistedApplications : []
        whitelistedNotifyRcNames: globals.inhibited ? notificationSettings.doNotDisturbPopupWhitelistedServices : []
        showJobs: notificationSettings.jobsInNotifications && !(plasmoid && plasmoid.location === PlasmaCore.Types.TopEdge)
        sortMode: NotificationManager.Notifications.SortByTypeAndUrgency
        sortOrder: Qt.AscendingOrder
        groupMode: NotificationManager.Notifications.GroupDisabled
        window: visualParent ? visualParent.Window.window : null
        urgencies: {
            var urgencies = 0;

            if (!globals.inhibited || notificationSettings.criticalPopupsInDoNotDisturbMode) {
                urgencies |= NotificationManager.Notifications.CriticalUrgency;
            }

            if (!globals.inhibited) {
                urgencies |= NotificationManager.Notifications.NormalUrgency;
            }

            if (!globals.inhibited && notificationSettings.lowPriorityPopups) {
                urgencies |=NotificationManager.Notifications.LowUrgency;
            }

            return urgencies;
        }
    }

    property var seenContent: ({})
    property var realertIds: []

    property QtObject updateWatchModel: NotificationManager.Notifications {
        showExpired: true
        showDismissed: true
        showAddedDuringInhibition: true
        showJobs: false
        groupMode: NotificationManager.Notifications.GroupDisabled
    }

    property Connections updateWatch: Connections {
        target: globals.updateWatchModel
        function onRowsInserted(parent, first, last) {
            globals.watchRows(first, last, false);
        }
        function onDataChanged(topLeft, bottomRight) {
            globals.watchRows(topLeft.row, bottomRight.row, true);
        }
        function onRowsRemoved() {
            const model = globals.updateWatchModel;
            const kept = {};
            for (let row = 0; row < model.rowCount(); ++row) {
                const id = model.data(model.index(row, 0), NotificationManager.Notifications.IdRole);
                if (globals.seenContent[id] !== undefined) {
                    kept[id] = globals.seenContent[id];
                }
            }
            globals.seenContent = kept;
        }
        function onModelReset() {
            globals.seenContent = ({});
        }
    }

    function contentAt(model, index) {
        return [model.data(index, NotificationManager.Notifications.SummaryRole) || "",
                model.data(index, NotificationManager.Notifications.BodyRole) || "",
                (model.data(index, NotificationManager.Notifications.ActionLabelsRole) || []).join("\u0001")].join("\u0002");
    }

    function watchRows(first, last, changed) {
        const model = updateWatchModel;
        for (let row = first; row <= last; ++row) {
            const index = model.index(row, 0);
            const id = model.data(index, NotificationManager.Notifications.IdRole);
            const content = contentAt(model, index);
            const before = seenContent[id];
            seenContent[id] = content;
            if (!changed || before === undefined || before === content
                    || String(model.data(index, NotificationManager.Notifications.CategoryRole) || "").startsWith("x-kernora.timer.")
                    || !model.data(index, NotificationManager.Notifications.ExpiredRole)
                    || model.data(index, NotificationManager.Notifications.WasAddedDuringInhibitionRole)
                    || (model.data(index, NotificationManager.Notifications.UrgencyRole) & popupNotificationsModel.urgencies) === 0
                    || shadeOpen) {
                continue;
            }
            if (realertIds.indexOf(id) < 0) {
                realertIds.push(id);
            }
            Qt.callLater(realert);
        }
    }

    function realert() {
        const ids = realertIds;
        realertIds = [];
        const model = updateWatchModel;
        for (let row = 0; row < model.rowCount() && ids.length > 0; ++row) {
            const index = model.index(row, 0);
            const at = ids.indexOf(model.data(index, NotificationManager.Notifications.IdRole));
            if (at >= 0) {
                ids.splice(at, 1);
                model.setData(index, false, NotificationManager.Notifications.ExpiredRole);
            }
        }
    }

    property QtObject notificationSettings: NotificationManager.Settings {
        onNotificationsInhibitedUntilChanged: globals.checkInhibition()
    }

    property QtObject tasksModel: TaskManager.TasksModel {
        groupMode: TaskManager.TasksModel.GroupApplications
        groupInline: false
    }

    property QtObject timeSource: P5Support.DataSource {
        engine: "time"
        connectedSources: ["Local"]
        interval: 60000
        intervalAlignment: P5Support.Types.AlignToMinute
        onDataChanged: {
            checkInhibition();
            globals.timeChanged();
        }
    }

    property Instantiator popupInstantiator: Instantiator {
        model: popupNotificationsModel
        delegate: HeadsUpEntry {
            id: entry

            notificationId: model.notificationId
            created: model.updated || model.created
            appKey: model.desktopEntry || model.applicationName || ""
            critical: model.urgency === NotificationManager.Notifications.CriticalUrgency

            modelTimeout: model.timeout
            defaultTimeout: notificationSettings.popupTimeout + (model.urls && model.urls.length > 0 ? 5000 : 0)
            dismissTimeout: !notificationSettings.permanentJobPopups
                            && model.type === NotificationManager.Notifications.JobType
                            && model.jobState !== NotificationManager.Notifications.JobStateStopped
                            ? defaultTimeout : 0

            modelInterface {
                notificationType: model.type
                notificationId: model.notificationId

                applicationName: model.applicationName
                applicationIconSource: model.applicationIconName
                desktopEntry: model.desktopEntry || ""
                notifyRcName: model.notifyRcName || ""
                originName: model.originName || ""

                time: model.updated || model.created
                alertTime: model.updated || model.created

                configurable: model.configurable
                dismissable: model.type === NotificationManager.Notifications.JobType
                    && model.jobState !== NotificationManager.Notifications.JobStateStopped
                    && notificationSettings.permanentJobPopups
                closable: model.closable

                summary: model.summary
                body: model.body || ""
                accessibleDescription: model.accessibleDescription
                icon: model.image || model.iconName
                iconName: model.iconName || ""
                category: model.category || ""
                hasDefaultAction: model.hasDefaultAction || entry.fallbackAction
                bodyCursorShape: entry.modelInterface.hasDefaultAction ? Qt.PointingHandCursor : 0

                urls: model.urls || []
                urgency: model.urgency || NotificationManager.Notifications.NormalUrgency

                jobState: model.jobState || 0
                percentage: model.percentage || 0
                jobError: model.jobError || 0
                suspendable: !!model.suspendable
                killable: !!model.killable
                jobDetails: model.jobDetails || null

                configureActionLabel: model.configureActionLabel || ""
                actionNames: model.actionNames
                actionLabels: model.actionLabels

                hasReplyAction: model.hasReplyAction || false
                replyActionLabel: model.replyActionLabel || ""
                replyPlaceholderText: model.replyPlaceholderText || ""
                replySubmitButtonText: model.replySubmitButtonText || ""
                replySubmitButtonIconName: model.replySubmitButtonIconName || ""

                onTimeChanged: globals.headsUp.update(entry)
                onBodyClicked: globals.headsUp.tap(entry)
                onCloseClicked: popupNotificationsModel.close(popupNotificationsModel.index(index, 0))
                onDismissClicked: model.dismissed = true
                onConfigureClicked: {
                    globals.configureApp(model.desktopEntry || "", model.notifyRcName || "");
                    globals.headsUp.release(entry);
                }
                onDefaultActionInvoked: {
                    if (defaultActionFallbackWindowIdx) {
                        if (!defaultActionFallbackWindowIdx.valid) {
                            console.warn("Failed fallback notification activation as window no longer exists");
                            return;
                        }

                        if (tasksModel.data(defaultActionFallbackWindowIdx, TaskManager.AbstractTasksModel.IsGroupParent)) {
                            let highestStacking = -1;
                            let highestIdx = undefined;

                            for (let i = 0; i < tasksModel.rowCount(defaultActionFallbackWindowIdx); ++i) {
                                const idx = tasksModel.index(i, 0, defaultActionFallbackWindowIdx);

                                const stacking = tasksModel.data(idx, TaskManager.AbstractTasksModel.StackingOrder);

                                if (stacking > highestStacking) {
                                    highestStacking = stacking;
                                    highestIdx = tasksModel.makePersistentModelIndex(defaultActionFallbackWindowIdx.row, i);
                                }
                            }

                            if (highestIdx && highestIdx.valid) {
                                tasksModel.requestActivate(highestIdx);
                                if (!model.resident) {
                                    popupNotificationsModel.close(popupNotificationsModel.index(index, 0))
                                }

                            }
                            return;
                        }

                        tasksModel.requestActivate(defaultActionFallbackWindowIdx);
                        if (!model.resident) {
                            popupNotificationsModel.close(popupNotificationsModel.index(index, 0))
                        }
                        return;
                    }

                    const behavior = model.resident ? NotificationManager.Notifications.None : NotificationManager.Notifications.Close;
                    popupNotificationsModel.invokeDefaultAction(popupNotificationsModel.index(index, 0), behavior)
                }
                onActionInvoked: actionName => {
                    const behavior = model.resident ? NotificationManager.Notifications.None : NotificationManager.Notifications.Close;
                    popupNotificationsModel.invokeAction(popupNotificationsModel.index(index, 0), actionName, behavior)
                }
                onReplied: text => {
                    const behavior = model.resident ? NotificationManager.Notifications.None : NotificationManager.Notifications.Close;
                    popupNotificationsModel.reply(popupNotificationsModel.index(index, 0), text, behavior);
                }
                onOpenUrl: url => {
                    Qt.openUrlExternally(url);
                    if (model.resident) {
                        model.expired = true;
                    } else {
                        popupNotificationsModel.close(popupNotificationsModel.index(index, 0))
                    }
                }
                onFileActionInvoked: action => {
                    if (!model.resident
                        || (action.objectName === "movetotrash" || action.objectName === "deletefile")) {
                        popupNotificationsModel.close(popupNotificationsModel.index(index, 0));
                    } else {
                        model.expired = true;
                    }
                }
                onForceActiveFocusRequested: globals.headsUp.requestActivate()

                onSuspendJobClicked: popupNotificationsModel.suspendJob(popupNotificationsModel.index(index, 0))
                onResumeJobClicked: popupNotificationsModel.resumeJob(popupNotificationsModel.index(index, 0))
                onKillJobClicked: popupNotificationsModel.killJob(popupNotificationsModel.index(index, 0))
            }

            onHoverEntered: model.read = true
            onAdmitted: peek => {
                if (peek) {
                    globals.headsUp.add(entry);
                } else {
                    const headsUp = globals.headsUp;
                    Qt.callLater(() => headsUp.release(entry));
                }
            }
            onExpired: {
                if (model.transient) {
                    popupNotificationsModel.expire(popupNotificationsModel.index(index, 0))
                } else {
                    model.expired = true;
                }
            }

            Component.onCompleted: {
                if (globals.inhibited) {
                    model.wasAddedDuringInhibition = false;
                }

                if (model.type === NotificationManager.Notifications.NotificationType && model.desktopEntry) {
                    if (!model.notifyRcName) {
                        notificationSettings.registerKnownApplication(model.desktopEntry);
                        notificationSettings.save();
                    }

                    if (!model.hasDefaultAction) {
                        for (let i = 0; i < tasksModel.rowCount(); ++i) {
                            const idx = tasksModel.index(i, 0);

                            const appId = tasksModel.data(idx, TaskManager.AbstractTasksModel.AppId);
                            if (appId === model.desktopEntry + ".desktop") {
                                defaultActionFallbackWindowIdx = tasksModel.makePersistentModelIndex(i);
                                fallbackAction = true;
                                break;
                            }
                        }
                    }
                }

                popupNotificationsModel.stopTimeout(popupNotificationsModel.index(index, 0));
            }
        }
        onObjectAdded: (index, object) => object.start()
        onObjectRemoved: (index, object) => {
            popupNotificationsModel.startTimeout(object.notificationId);
            globals.headsUp.remove(object);
        }
    }

    property QtObject pulseAudio: Loader {
        source: "PulseAudio.qml"
    }

    property Binding serverInhibitedBinding: Binding {
        target: NotificationManager.Server
        property: "inhibited"
        value: globals.inhibited
        restoreMode: Binding.RestoreBinding
    }

    function toggleDoNotDisturbMode() {
        var oldInhibited = globals.inhibited;
        if (oldInhibited) {
            globals.revokeInhibitions();
        } else {
            var d = new Date();
            d.setFullYear(d.getFullYear() + 1);
            notificationSettings.notificationsInhibitedUntil = d;
            notificationSettings.save();
        }

        checkInhibition();

        if (globals.inhibited !== oldInhibited) {
            shortcuts.showDoNotDisturbOsd(globals.inhibited);
        }
    }

    property Notifications.GlobalShortcuts shortcuts: Notifications.GlobalShortcuts {
        onToggleDoNotDisturbTriggered: globals.toggleDoNotDisturbMode()
    }
}
