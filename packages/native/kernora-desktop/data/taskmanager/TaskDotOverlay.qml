/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2017 The Android Open Source Project
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes
import org.kde.notificationmanager as NotificationManager
import org.kernora.m3
import org.kernora.system

Item {
    id: root

    readonly property var shapePoints: ({
        circle: [0.8536, 0.1464],
        square: [0.9018, 0.0982],
        four_sided_cookie: [0.9167, 0.0833],
        seven_sided_cookie: [0.8467, 0.1533],
        arch: [0.8536, 0.1464]
    })
    readonly property var point: shapePoints[String(shapeEntry.value)] || shapePoints.circle
    readonly property real iconSize: Math.min(icon.paintedWidth, icon.paintedHeight)
    readonly property real iconLeft: (icon.width - iconSize) / 2
    readonly property real iconTop: (icon.height - iconSize) / 2
    readonly property int dotSize: Math.max(1, Math.round(0.228 * iconSize))
    readonly property real blur: dotSize / 24
    readonly property real sigma: blur * 0.57735 + 0.5
    readonly property real centerX: iconLeft + iconSize * (0.04 + 0.92 * point[0])
    readonly property real centerY: iconTop + iconSize * (0.04 + 0.92 * point[1])
    property bool posted: false
    property int revision: 0
    readonly property bool allowed: {
        root.revision;
        return settings.badgesInTaskManager && task.appId !== ""
            && (settings.applicationBehavior(task.appId) & NotificationManager.Settings.ShowBadges) !== 0;
    }
    readonly property bool dotted: allowed && posted
    property real dotScale: 0
    property bool ready: false

    z: 1

    onDottedChanged: {
        if (!ready) {
            return;
        }
        scaleAnimation.stop();
        if (root.visible && task.visible) {
            scaleAnimation.to = dotted ? 1 : 0;
            scaleAnimation.start();
        } else {
            dotScale = dotted ? 1 : 0;
        }
    }

    function recount() {
        for (let i = 0; i < feed.rowCount(); ++i) {
            const index = feed.index(i, 0);
            if (feed.data(index, NotificationManager.Notifications.DesktopEntryRole) === task.appId
                    && (feed.data(index, NotificationManager.Notifications.SummaryRole) || feed.data(index, NotificationManager.Notifications.BodyRole))) {
                posted = true;
                return;
            }
        }
        posted = false;
    }

    Component.onCompleted: {
        recount();
        dotScale = dotted ? 1 : 0;
        ready = true;
    }

    Connections {
        target: task
        function onAppIdChanged() {
            root.recount();
        }
    }

    NumberAnimation {
        id: scaleAnimation
        target: root
        property: "dotScale"
        duration: Math.max(1, Math.round(300 * M3.motionScale))
        easing.type: Easing.InOutSine
    }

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
        onSettingsChanged: root.revision += 1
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
        onCountChanged: Qt.callLater(root.recount)
        onDataChanged: Qt.callLater(root.recount)
        onModelReset: Qt.callLater(root.recount)
    }

    Item {
        id: dot

        readonly property real reach: root.dotSize / 2 + root.sigma * 3

        visible: root.dotScale > 0
        x: Math.round(root.centerX) - reach
        y: Math.round(root.centerY) - reach
        width: reach * 2
        height: reach * 2
        scale: root.dotScale

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: RadialGradient {
                    centerX: dot.reach
                    centerY: dot.reach
                    centerRadius: dot.reach
                    focalX: centerX
                    focalY: centerY
                    GradientStop { position: root.dotSize / 2 / dot.reach; color: Qt.rgba(0, 0, 0, 0.5 * 88 / 255) }
                    GradientStop { position: (root.dotSize / 2 + root.sigma) / dot.reach; color: Qt.rgba(0, 0, 0, 0.16 * 88 / 255) }
                    GradientStop { position: (root.dotSize / 2 + root.sigma * 2) / dot.reach; color: Qt.rgba(0, 0, 0, 0.023 * 88 / 255) }
                    GradientStop { position: 1; color: "transparent" }
                }

                PathAngleArc {
                    centerX: dot.reach
                    centerY: dot.reach
                    radiusX: dot.reach
                    radiusY: dot.reach
                    startAngle: 0
                    sweepAngle: 360
                }
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: root.dotSize
            height: root.dotSize
            radius: root.dotSize / 2
            antialiasing: true
            color: M3.dark ? M3.accent3_100 : M3.accent3_200
        }
    }
}
