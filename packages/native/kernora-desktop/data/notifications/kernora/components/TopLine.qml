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
    property bool nameless: false

    readonly property bool titleTruncated: titleLabel.truncated
    readonly property string remaining: remainingText()
    property string shortTime: ""

    property real leadOpacity: 1
    property real leadShiftX: 0
    property real leadShiftY: 0
    property real partsOpacity: 1
    property real extrasOpacity: partsOpacity
    property real bulletOpacity: partsOpacity
    property bool bulletStays: false
    property real partsShiftX: 0
    property real partsShiftY: 0
    readonly property real leadY: titleLabel.y
    readonly property Item lastPart: partItems.count > 0 ? partItems.itemAt(partItems.count - 1) : null
    readonly property real partsX: lastPart ? lastPart.x + lastPart.textX : 0
    readonly property real partsY: lastPart ? lastPart.y : 0

    readonly property string leadText: header ? (nameless && parts.length > 0 ? "" : modelInterface.applicationName) : (title || modelInterface.applicationName)
    readonly property var parts: [withApp && title ? modelInterface.applicationName : "", modelInterface.originText, remaining, modelInterface.showWhen ? shortTime : ""].filter(part => part && part.length > 0)

    spacing: 0

    function updateTime() {
        shortTime = generateTime();
    }

    function generateTime() {
        const time = modelInterface.time;
        if (!time || isNaN(time.getTime())) {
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
            return i18ndp("kernora-notifications", "%1 sec left", "%1 secs left", Math.round(eta));
        }
        if (eta < 60 * 60) {
            return i18ndp("kernora-notifications", "%1 min left", "%1 mins left", Math.round(eta / 60));
        }
        if (eta < 24 * 60 * 60) {
            return i18ndp("kernora-notifications", "%1 hour left", "%1 hours left", Math.round(eta / 60 / 60));
        }
        return i18ndp("kernora-notifications", "%1 day left", "%1 days left", Math.round(eta / 60 / 60 / 24));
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
        role: topLine.header ? "bodySmall" : topLine.modelInterface.titleRole
        color: topLine.header ? topLine.modelInterface.headerColor : topLine.modelInterface.contentColor
        maximumLineCount: 1
        visible: text !== ""
        text: topLine.leadText
        opacity: topLine.leadOpacity
        transform: Translate {
            x: topLine.leadShiftX
            y: topLine.leadShiftY
        }
    }

    Repeater {
        id: partItems
        model: topLine.parts.length

        Item {
            required property int index
            readonly property string partText: topLine.parts[index] ?? ""
            readonly property bool last: index === topLine.parts.length - 1
            readonly property real textX: partLabel.x

            opacity: last ? 1 : topLine.extrasOpacity
            transform: Translate {
                x: topLine.partsShiftX
                y: topLine.partsShiftY
            }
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
                x: M3.classic && index === 0 && !topLine.header ? 4 : 3
                visible: index > 0 || topLine.leadText !== ""
                opacity: parent.last ? topLine.bulletOpacity : 1
                role: "bodySmall"
                color: topLine.modelInterface.headerColor
                text: "\u2022"
                transform: Translate {
                    x: bullet.parent.last && topLine.bulletStays ? -topLine.partsShiftX : 0
                    y: bullet.parent.last && topLine.bulletStays ? -topLine.partsShiftY : 0
                }
            }

            MText {
                id: partLabel
                x: bullet.visible ? bullet.x + bullet.implicitWidth + 4 : 0
                width: parent.width - x
                opacity: parent.last ? topLine.partsOpacity : 1
                role: "bodySmall"
                color: topLine.modelInterface.headerColor
                maximumLineCount: 1
                text: parent.partText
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
        opacity: topLine.partsOpacity
        transform: Translate {
            x: topLine.partsShiftX
            y: topLine.partsShiftY
        }
        source: PixelGlyphs.alerted
        isMask: true
        roundToIconSize: false
        color: topLine.modelInterface.headerColor
    }

    Item {
        Layout.fillWidth: true
    }
}
