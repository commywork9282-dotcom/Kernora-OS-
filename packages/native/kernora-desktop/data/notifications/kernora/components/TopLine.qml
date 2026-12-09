/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "../global"

RowLayout {
    id: topLine

    property ModelInterface modelInterface
    property string title
    property bool header: false
    property bool withApp: false

    readonly property bool titleTruncated: titleLabel.truncated
    readonly property string timeText: remainingText() || shortTime
    property string shortTime: ""

    readonly property string leadText: header ? modelInterface.applicationName : (title || modelInterface.applicationName)
    readonly property var parts: [withApp && title ? modelInterface.applicationName : "", modelInterface.originText, modelInterface.showWhen ? timeText : ""].filter(part => part && part.length > 0)

    spacing: 0

    function updateTime() {
        shortTime = generateTime();
    }

    function generateTime() {
        const time = modelInterface.time;
        if (!time || isNaN(time.getTime())
                || modelInterface.jobState === NotificationManager.Notifications.JobStateRunning
                || modelInterface.jobState === NotificationManager.Notifications.JobStateSuspended) {
            return "";
        }

        const now = new Date();
        const duration = Math.abs(now.getTime() - time.getTime());
        if (duration < 60 * 1000) {
            return i18nd("kernora-notifications", "now");
        }
        if (duration < 60 * 60 * 1000) {
            return i18nd("kernora-notifications", "%1m", Math.floor(duration / (60 * 1000)));
        }
        if (duration < 24 * 60 * 60 * 1000) {
            return i18nd("kernora-notifications", "%1h", Math.floor(duration / (60 * 60 * 1000)));
        }
        if (duration < 365 * 24 * 60 * 60 * 1000) {
            const day = date => Math.floor(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()) / (24 * 60 * 60 * 1000));
            return i18nd("kernora-notifications", "%1d", Math.max(Math.abs(day(now) - day(time)), 1));
        }
        return i18nd("kernora-notifications", "%1y", Math.floor(duration / (365 * 24 * 60 * 60 * 1000)));
    }

    function remainingText() {
        if (modelInterface.notificationType !== NotificationManager.Notifications.JobType
            || modelInterface.jobState !== NotificationManager.Notifications.JobStateRunning) {
            return "";
        }

        const details = modelInterface.jobDetails;
        if (!details || !details.speed) {
            return "";
        }

        const remaining = details.totalBytes - details.processedBytes;
        if (remaining <= 0) {
            return "";
        }

        const eta = remaining / details.speed;
        if (eta < 0.5) {
            return "";
        }
        if (eta < 60) {
            return i18ndcp("plasma_applet_org.kde.plasma.notifications", "seconds remaining, keep short",
                           "%1 s remaining", "%1 s remaining", Math.round(eta));
        }
        if (eta < 60 * 60) {
            return i18ndcp("plasma_applet_org.kde.plasma.notifications", "minutes remaining, keep short",
                           "%1 min remaining", "%1 min remaining", Math.round(eta / 60));
        }
        if (eta < 60 * 60 * 5) {
            return i18ndcp("plasma_applet_org.kde.plasma.notifications", "hours remaining, keep short",
                           "%1 h remaining", "%1 h remaining", Math.round(eta / 60 / 60));
        }
        return "";
    }

    Component.onCompleted: updateTime()

    Connections {
        target: Globals
        function onTimeChanged() {
            topLine.updateTime();
        }
    }

    Connections {
        target: topLine.modelInterface
        function onTimeChanged() {
            topLine.updateTime();
        }
        function onJobStateChanged() {
            topLine.updateTime();
        }
    }

    MText {
        id: titleLabel
        Layout.alignment: Qt.AlignBaseline
        Layout.fillWidth: true
        Layout.preferredWidth: Math.ceil(implicitWidth)
        Layout.maximumWidth: Math.ceil(implicitWidth)
        role: topLine.header ? "bodySmall" : "bodyMedium"
        color: topLine.header ? topLine.modelInterface.headerColor : topLine.modelInterface.contentColor
        maximumLineCount: 1
        text: topLine.leadText
    }

    Repeater {
        model: topLine.parts

        Item {
            required property string modelData
            required property int index

            Layout.alignment: Qt.AlignBaseline
            Layout.fillWidth: true
            Layout.preferredWidth: implicitWidth
            Layout.maximumWidth: implicitWidth
            Layout.minimumWidth: index === topLine.parts.length - 1 ? implicitWidth : Math.min(implicitWidth, 48)
            implicitWidth: Math.ceil(partLabel.x + partLabel.implicitWidth)
            implicitHeight: partLabel.implicitHeight
            baselineOffset: partLabel.baselineOffset

            MText {
                id: bullet
                x: index === 0 && !topLine.header ? 4 : 3
                role: "bodySmall"
                color: topLine.modelInterface.headerColor
                text: "\u2022"
            }

            MText {
                id: partLabel
                x: bullet.x + bullet.implicitWidth + 4
                width: parent.width - x
                role: "bodySmall"
                color: topLine.modelInterface.headerColor
                maximumLineCount: 1
                text: modelData
            }
        }
    }

    Kirigami.Icon {
        Layout.alignment: Qt.AlignBaseline
        Layout.leftMargin: 5
        Layout.preferredWidth: 14
        Layout.preferredHeight: 14
        baselineOffset: 12.7
        visible: topLine.modelInterface.alertedRecently && topLine.modelInterface.showWhen
        source: PixelGlyphs.alerted
        isMask: true
        roundToIconSize: false
        color: topLine.modelInterface.headerColor
    }

    Item {
        Layout.fillWidth: true
    }
}
