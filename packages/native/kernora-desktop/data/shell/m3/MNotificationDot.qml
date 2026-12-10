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
    property real accept: 0
    property string shape: "circle"
    property real iconSize: Math.min(width, height)
    property color baseColor: M3.dark ? M3.accent3_100 : M3.accent3_200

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
    readonly property real drawnRadius: dotSize / 2 + dotSize / 12
    readonly property real centerX: iconLeft + iconSize * (0.04 + 0.92 * point[0])
    readonly property real centerY: iconTop + iconSize * (0.04 + 0.92 * point[1])
    readonly property color dotColor: pixelColor(baseColor)
    property real dotScale: 0
    property bool ready: false

    function linear(c: real): real {
        return c < 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
    }

    function pivot(c: real): real {
        return c > 0.008856 ? Math.pow(c, 1 / 3) : (903.3 * c + 16) / 116;
    }

    function unpivot(f: real): real {
        const cube = f * f * f;
        return cube > 0.008856 ? cube : (116 * f - 16) / 903.3;
    }

    function channel(c: real): real {
        const v = c > 0.0031308 ? 1.055 * Math.pow(c, 1 / 2.4) - 0.055 : 12.92 * c;
        return Math.min(255, Math.max(0, Math.round(v * 255))) / 255;
    }

    function pixelColor(c: color): color {
        const r = linear(c.r);
        const g = linear(c.g);
        const b = linear(c.b);
        const y = r * 0.2126 + g * 0.7152 + b * 0.0722;
        if (y >= 0.7) {
            return c;
        }
        const fy = pivot(y);
        const labA = 500 * (pivot((r * 0.4124 + g * 0.3576 + b * 0.1805) / 0.95047) - fy);
        const labB = 200 * (fy - pivot((r * 0.0193 + g * 0.1192 + b * 0.9505) / 1.08883));
        const ly = (70 + 16) / 116;
        const nx = unpivot(labA / 500 + ly) * 0.95047;
        const ny = ly * ly * ly;
        const nz = unpivot(ly - labB / 200) * 1.08883;
        return Qt.rgba(channel(nx * 3.2406 + ny * -1.5372 + nz * -0.4986),
                       channel(nx * -0.9689 + ny * 1.8758 + nz * 0.0415),
                       channel(nx * 0.0557 + ny * -0.2040 + nz * 1.0570), 1);
    }

    function animateTo(target: real): void {
        scaleAnimation.stop();
        scaleAnimation.to = target;
        scaleAnimation.start();
    }

    function popIn(): void {
        if (!ready || !dotted || suppressed) {
            return;
        }
        scaleAnimation.stop();
        dotScale = 0;
        animateTo(1);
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

        visible: !root.suppressed && scale > 0
        x: root.centerX - root.drawnRadius
        y: root.centerY - root.drawnRadius
        width: root.drawnRadius * 2
        height: root.drawnRadius * 2
        scale: Math.max(0, root.dotScale - root.accept)

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.GeometryRenderer

            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: RadialGradient {
                    centerX: root.drawnRadius
                    centerY: root.drawnRadius
                    centerRadius: root.drawnRadius
                    focalX: centerX
                    focalY: centerY
                    GradientStop { position: 0.3; color: "black" }
                    GradientStop { position: 1; color: "transparent" }
                }

                PathAngleArc {
                    centerX: root.drawnRadius
                    centerY: root.drawnRadius
                    radiusX: root.drawnRadius
                    radiusY: root.drawnRadius
                    startAngle: 0
                    sweepAngle: 360
                }
            }
        }

        Rectangle {
            x: root.drawnRadius - width / 2
            y: root.drawnRadius - height / 2
            width: root.dotSize
            height: root.dotSize
            radius: root.dotSize / 2
            antialiasing: true
            color: root.dotColor
        }
    }
}
