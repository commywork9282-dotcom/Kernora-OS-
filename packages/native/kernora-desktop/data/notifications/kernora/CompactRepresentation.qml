/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Window

import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

import org.kernora.m3
import org.kernora.bartint

import "global"

MouseArea {
    id: compactRoot

    Layout.minimumWidth: Plasmoid.formFactor === PlasmaCore.Types.Horizontal ? height : 24
    Layout.minimumHeight: Plasmoid.formFactor === PlasmaCore.Types.Vertical ? width : 24 + 2 * 12

    acceptedButtons: Qt.LeftButton | Qt.MiddleButton

    property int activeCount: 0
    property int unreadCount: 0

    property int jobsCount: 0
    property int jobsPercentage: 0

    property bool inhibited: false
    property bool broken: false

    readonly property bool bar: Plasmoid.location === PlasmaCore.Types.TopEdge
    readonly property bool clear: bar && !(Plasmoid.containmentDisplayHints & PlasmaCore.Types.ContainmentPrefersOpaqueBackground)
    readonly property color ink: root.shadeOpening ? (bar ? M3.primaryContent : M3.secondaryContainerContent) : clear ? BarTint.ink(Screen.name, "right") : M3.surfaceContent

    readonly property bool covered: root.shadeCovering
    onCoveredChanged: {
        emerge.stop();
        if (covered) {
            opacity = 0;
        } else {
            emerge.start();
        }
    }

    SequentialAnimation {
        id: emerge
        PauseAnimation {
            duration: Math.round(50 * M3.motionScale)
        }
        NumberAnimation {
            target: compactRoot
            property: "opacity"
            to: 1
            duration: Math.round(320 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
    }

    property bool wasExpanded: false
    onPressed: wasExpanded = root.shadeOpening
    onClicked: mouse => {
        if (mouse.button === Qt.MiddleButton) {
            Globals.toggleDoNotDisturbMode();
        } else {
            if (wasExpanded) {
                root.closeShade();
            } else {
                root.openShade();
            }
        }
    }

    hoverEnabled: true

    Rectangle {
        id: container
        anchors.centerIn: parent
        width: Math.min(compactRoot.bar ? 28 : 40, compactRoot.width, compactRoot.height)
        height: width
        radius: width / 2
        color: root.shadeOpening ? (compactRoot.bar ? M3.primary : M3.secondaryContainer) : "transparent"
        Behavior on color {
            ColorAnimation {
                duration: M3.durationMedium1
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }

        MStateLayer {
            radius: container.radius
            color: compactRoot.ink
            hovered: compactRoot.containsMouse
            pressed: compactRoot.pressed
            pressPoint: Qt.point(compactRoot.mouseX - container.x, compactRoot.mouseY - container.y)
        }
    }

    Canvas {
        id: ring
        anchors.fill: container
        visible: compactRoot.jobsCount > 0
        renderStrategy: Canvas.Cooperative

        readonly property real stroke: 3
        readonly property real r: width / 2 - stroke / 2 - 1
        readonly property bool indeterminate: compactRoot.jobsPercentage <= 0
        readonly property real sweep: indeterminate ? 90 : Math.min(360, 360 * compactRoot.jobsPercentage / 100)
        readonly property real gap: 2
        readonly property color arcColor: root.shadeOpening ? compactRoot.ink : M3.primary
        readonly property color trackColor: root.shadeOpening ? Qt.alpha(compactRoot.ink, 0.3) : M3.secondaryContainer

        property real spin: 0
        NumberAnimation on spin {
            running: ring.visible && ring.indeterminate
            from: 0
            to: 360
            duration: 1200
            loops: Animation.Infinite
        }

        onSpinChanged: requestPaint()
        onSweepChanged: requestPaint()
        onArcColorChanged: requestPaint()
        onTrackColorChanged: requestPaint()
        onVisibleChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            if (r <= stroke) {
                return;
            }
            const cx = width / 2;
            const cy = height / 2;
            const start = (indeterminate ? spin : 0) * Math.PI / 180 - Math.PI / 2;
            const span = sweep * Math.PI / 180;
            const cut = (stroke + gap) / r;
            ctx.lineWidth = stroke;
            ctx.lineCap = "round";

            const rest = 2 * Math.PI - span - 2 * cut;
            if (span < 2 * Math.PI && rest > 0) {
                ctx.strokeStyle = trackColor;
                ctx.beginPath();
                ctx.arc(cx, cy, r, start + span + cut, start + span + cut + rest, false);
                ctx.stroke();
            }
            if (span > 0) {
                ctx.strokeStyle = arcColor;
                ctx.beginPath();
                ctx.arc(cx, cy, r, start, start + span, false);
                ctx.stroke();
            }
        }
    }

    NotificationBell {
        id: barBell
        visible: compactRoot.bar && !(M3.classic ? compactRoot.inhibited : compactRoot.broken)
        anchors.fill: container
        iconHeight: compactRoot.jobsCount > 0 ? 12 : 16
        unread: compactRoot.unreadCount > 0
        tintDot: root.shadeOpening
        color: compactRoot.ink
        Behavior on iconHeight {
            NumberAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
            }
        }
    }

    MIcon {
        id: bell
        visible: !barBell.visible
        anchors.centerIn: container
        size: compactRoot.jobsCount > 0 ? (compactRoot.bar ? 14 : 18) : (compactRoot.bar ? 18 : 24)
        color: compactRoot.ink
        source: compactRoot.bar
            ? (compactRoot.inhibited ? "kernora-bar-notifications-off" : "kernora-bar-notifications")
            : (compactRoot.inhibited ? "notifications-disabled" : "notification-inactive")
        Behavior on size {
            NumberAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
            }
        }

        Rectangle {
            x: parent.width - width * 0.75
            y: -height * 0.1
            width: 8
            height: 8
            radius: 4
            color: M3.error
            visible: !compactRoot.bar && compactRoot.unreadCount > 0 && !compactRoot.inhibited && compactRoot.jobsCount === 0
            scale: visible ? 1 : 0
            Behavior on scale {
                NumberAnimation {
                    duration: M3.durationMedium2
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }
        }
    }
}
