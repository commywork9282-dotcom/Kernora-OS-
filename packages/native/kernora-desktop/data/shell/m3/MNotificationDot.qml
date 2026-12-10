/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2017 The Android Open Source Project
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property bool dotted: false
    property bool suppressed: false
    property string shape: "circle"
    property real iconSize: Math.min(width, height)

    readonly property var shapePoints: ({
        circle: [0.8536, 0.1464],
        square: [0.9018, 0.0982],
        four_sided_cookie: [0.9167, 0.0833],
        seven_sided_cookie: [0.8467, 0.1533],
        arch: [0.8536, 0.1464]
    })
    readonly property var point: shapePoints[shape] || shapePoints.circle
    readonly property real iconLeft: (width - iconSize) / 2
    readonly property real iconTop: (height - iconSize) / 2
    readonly property int dotSize: Math.max(1, Math.round(0.228 * iconSize))
    readonly property real sigma: dotSize / 24 * 0.57735 + 0.5
    readonly property real centerX: iconLeft + iconSize * (0.04 + 0.92 * point[0])
    readonly property real centerY: iconTop + iconSize * (0.04 + 0.92 * point[1])
    property real dotScale: 0
    property bool ready: false

    function animateTo(target: real): void {
        scaleAnimation.stop();
        scaleAnimation.to = target;
        scaleAnimation.start();
    }

    onDottedChanged: {
        if (!ready) {
            return;
        }
        if (visible && !suppressed) {
            animateTo(dotted ? 1 : 0);
        } else {
            scaleAnimation.stop();
            dotScale = dotted ? 1 : 0;
        }
    }

    onSuppressedChanged: {
        if (!ready || !dotted) {
            return;
        }
        if (suppressed) {
            scaleAnimation.stop();
            dotScale = 1;
        } else {
            dotScale = 0;
            animateTo(1);
        }
    }

    Component.onCompleted: {
        dotScale = dotted ? 1 : 0;
        ready = true;
    }

    NumberAnimation {
        id: scaleAnimation
        target: root
        property: "dotScale"
        duration: Math.max(1, Math.round(300 * M3.motionScale))
        easing.type: Easing.InOutSine
    }

    Item {
        id: dot

        readonly property real reach: root.dotSize / 2 + root.sigma * 3

        visible: !root.suppressed && root.dotScale > 0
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
