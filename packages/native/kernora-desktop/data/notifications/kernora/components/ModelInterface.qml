/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager
import org.kde.plasma.workspace.dbus as DBus

import org.kernora.m3

QtObject {
    id: root

    property int maximumLineCount: 0
    property int bodyCursorShape: Qt.ArrowCursor

    property int notificationType

    property bool inGroup: false
    property bool inHistory: false
    property bool revealButtons: true

    property var applicationIconSource
    property string desktopEntry
    property string notifyRcName
    property string applicationName
    property string originName

    property string summary
    property var time

    property bool configurable
    property bool dismissable
    property bool dismissed
    property bool closable

    property string body
    property string accessibleDescription
    property var icon
    property string iconName
    property string category
    property var notificationId: 0
    property bool groupHeader: false
    readonly property bool android: desktopEntry.startsWith("waydroid.")
    property var androidData: null
    property real androidDataId: 0
    property bool androidReady: !android
    readonly property var androidMessages: androidData ? (androidData.messages || []) : []
    readonly property bool conversation: androidData ? androidMessages.length > 0 || (androidData.pending || []).length > 0
                                                       || (androidData.callType || 0) > 0
                                                     : category === "im" || category.startsWith("im.")
        || (hasReplyAction && !!icon && (typeof icon !== "string" || icon.startsWith("/") || icon.startsWith("file:")))
    readonly property string timerState: category.startsWith("x-kernora.timer.") ? category.slice(16) : ""
    readonly property bool colorized: timerState === "expired"
    readonly property bool showWhen: timerState === ""
    readonly property string originText: timerState === "" && !android ? originName : ""
    readonly property string titleRole: M3.classic || timerState !== "" ? "bodyMedium" : "titleSmallEmphasized"
    readonly property color colorizedFill: M3.classic ? M3.accent1_700 : M3.darkScheme.primaryContainer
    readonly property color contentColor: colorized ? (M3.classic ? M3.accent1_100 : M3.darkScheme.primaryContainerContent) : M3.surfaceContent
    readonly property color headerColor: colorized ? M3.neutral1_100 : M3.surfaceContent
    readonly property real chronometerSeconds: {
        const match = /^([\u2212-])?(?:(\d+):)?(\d{1,2}):(\d{2})$/.exec(String(summary || "").trim());
        if (timerState === "" || !match) {
            return NaN;
        }
        const value = Number(match[2] || 0) * 3600 + Number(match[3]) * 60 + Number(match[4]);
        return match[1] ? -value : value;
    }
    readonly property bool chronometer: !isNaN(chronometerSeconds)
    readonly property bool chronometerTicking: chronometer && (timerState === "expired" || timerState === "running") && chronometerAnchor > 0
    readonly property real chronometerAnchor: time instanceof Date && !isNaN(time.getTime()) ? time.getTime() : 0
    property real chronometerNow: Date.now()
    readonly property string chronometerText: {
        if (!chronometer) {
            return summary;
        }
        let value = chronometerSeconds;
        if (chronometerTicking) {
            value -= Math.max(0, Math.floor((chronometerNow - chronometerAnchor) / 1000));
        }
        const total = Math.abs(value);
        const hours = Math.floor(total / 3600);
        const pad = number => (number < 10 ? "0" : "") + number;
        const text = (hours > 0 ? hours + ":" : "") + pad(Math.floor(total % 3600 / 60)) + ":" + pad(total % 60);
        return value < 0 ? "\u2212" + text : text;
    }
    property Timer chronometerTimer: Timer {
        onTriggered: root.updateChronometer()
    }

    function updateChronometer() {
        const now = Date.now();
        chronometerNow = now;
        if (!chronometerTicking) {
            chronometerTimer.stop();
            return;
        }
        const phase = ((now - chronometerAnchor) % 1000 + 1000) % 1000;
        chronometerTimer.interval = Math.max(16, 1002 - phase);
        chronometerTimer.restart();
    }

    onChronometerTickingChanged: updateChronometer()
    onChronometerAnchorChanged: updateChronometer()
    onChronometerSecondsChanged: updateChronometer()
    Component.onCompleted: {
        updateChronometer();
        refreshAlerted();
    }

    property var alertTime
    property bool alertedRecently: false
    property Timer alertExpiry: Timer {
        onTriggered: root.refreshAlerted()
    }

    function refreshAlerted() {
        const at = androidData && !groupHeader ? Number(androidData.alertedAt || 0)
                               : alertTime instanceof Date && !isNaN(alertTime.getTime()) ? alertTime.getTime() : 0;
        const left = at > 0 && timerState === "" && notificationType !== NotificationManager.Notifications.JobType ? at + 30000 - Date.now() : 0;
        alertedRecently = left > 0;
        if (left > 0) {
            alertExpiry.interval = Math.ceil(left);
            alertExpiry.restart();
        } else {
            alertExpiry.stop();
        }
    }

    onAlertTimeChanged: refreshAlerted()
    onAndroidDataChanged: refreshAlerted()
    onTimerStateChanged: refreshAlerted()
    onNotificationTypeChanged: refreshAlerted()

    property var urls: []
    property int urgency: NotificationManager.Notifications.NormalUrgency

    property int jobState
    property int percentage
    property int jobError: 0
    property bool suspendable
    property bool killable

    property QtObject jobDetails
    readonly property string jobOpenUrl: notificationType === NotificationManager.Notifications.JobType
                                         && jobState === NotificationManager.Notifications.JobStateStopped
                                         && !jobError && jobDetails ? (jobDetails.effectiveDestUrl || "").toString() : ""

    property string configureActionLabel
    property var actionNames: []
    property var actionLabels: []
    property bool hasDefaultAction

    property bool hasReplyAction
    property string replyActionLabel
    property string replyPlaceholderText
    property string replySubmitButtonText
    property string replySubmitButtonIconName
    property bool replying: false
    property bool hasPendingReply: false

    property int popupLeftPadding: 0
    property int popupTopPadding: 0
    property int popupRightPadding: 0
    property int popupBottomPadding: 0

    property real timeout
    property real remainingTime

    readonly property real textPreferredWidth: Kirigami.Units.gridUnit * 18

    signal bodyClicked
    signal closeClicked
    signal configureClicked
    signal dismissClicked
    signal actionInvoked(string actionName)
    signal defaultActionInvoked
    signal replied(string text)
    signal openUrl(string url)
    signal fileActionInvoked(QtObject action)
    signal forceActiveFocusRequested

    signal androidLoaded

    function refreshAndroid() {
        const id = Number(notificationId) || 0;
        if (!android || id <= 0) {
            return;
        }
        const reply = DBus.SessionBus.asyncCall({
            service: "org.kernora.AndroidNotify",
            path: "/org/kernora/AndroidNotify",
            iface: "org.kernora.AndroidNotify",
            member: "Rich",
            arguments: [new DBus.uint32(id)],
            signature: "(u)"
        });
        reply.finished.connect(() => {
            if (!root || (Number(root.notificationId) || 0) !== id) {
                return;
            }
            let data = null;
            if (!reply.isError) {
                const value = reply.value;
                const text = String(value !== null && typeof value === "object" ? value.value : value);
                try {
                    data = text ? JSON.parse(text) : null;
                } catch (error) {
                    data = null;
                }
            }
            if (data || root.androidDataId !== id) {
                root.androidData = data;
                root.androidDataId = id;
            }
            root.androidReady = true;
            root.androidLoaded();
        });
    }

    readonly property string androidAppIcon: android && androidData && androidData.launcherHidden && androidData.appIcon && androidData.folder ? androidData.folder + "/" + androidData.appIcon : ""

    function androidImage(name: string): string {
        return name && androidData && androidData.folder ? "file://" + androidData.folder + "/" + name : "";
    }

    function androidCommand(verb: string, index: int, text: string, value: real) {
        const id = Number(notificationId) || 0;
        if (!android || id <= 0) {
            return;
        }
        DBus.SessionBus.asyncCall({
            service: "org.kernora.AndroidNotify",
            path: "/org/kernora/AndroidNotify",
            iface: "org.kernora.AndroidNotify",
            member: "Command",
            arguments: [new DBus.uint32(id), new DBus.string(verb), new DBus.int32(index), new DBus.string(text), new DBus.int64(value)],
            signature: "(usisx)"
        });
    }

    property Connections replySent: Connections {
        target: root
        function onReplied() {
            Qt.callLater(() => root.replying = false);
        }
    }

    property Timer androidRefresh: Timer {
        interval: 0
        onTriggered: root.refreshAndroid()
    }

    onNotificationIdChanged: {
        if (androidData && androidDataId !== (Number(notificationId) || 0)) {
            androidData = null;
        }
        androidRefresh.restart();
    }
    onDesktopEntryChanged: androidRefresh.restart()
    onTimeChanged: {
        if (android) {
            androidRefresh.restart();
        }
    }
    onSummaryChanged: {
        if (android) {
            androidRefresh.restart();
        }
    }
    onBodyChanged: {
        if (android) {
            androidRefresh.restart();
        }
    }

    signal suspendJobClicked
    signal resumeJobClicked
    signal killJobClicked
}
