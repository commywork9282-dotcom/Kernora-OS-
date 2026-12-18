/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

Item {
    id: root

    anchors.fill: parent

    property real radius: 0
    property real topLeftRadius: radius
    property real topRightRadius: radius
    property real bottomLeftRadius: radius
    property real bottomRightRadius: radius
    readonly property real safeTopLeft: Math.max(0, topLeftRadius)
    readonly property real safeTopRight: Math.max(0, topRightRadius)
    readonly property real safeBottomLeft: Math.max(0, bottomLeftRadius)
    readonly property real safeBottomRight: Math.max(0, bottomRightRadius)
    property color color: M3.surfaceContent
    property bool hovered: false
    property bool pressed: false
    property bool focused: false
    property bool dragged: false
    property point pressPoint: Qt.point(width / 2, height / 2)
    property bool rippleEnabled: true
    property real pressedOpacity: M3.statePressed + 0.02
    property real hoverOpacity: M3.stateHover
    property real focusOpacity: M3.stateFocus
    property int stateDuration: M3.durationShort4
    property bool stateLinear: false
    property int growDuration: M3.durationLong2
    property var growEasing: M3.easingEmphasizedDecelerate

    readonly property bool soft: !M3.classic
    property real progress: 0
    property point touch: Qt.point(0, 0)
    property double enteredAt: 0
    readonly property real spread: Math.min(1, progress * 2)
    readonly property real softX: touch.x + (width / 2 - touch.x) * spread
    readonly property real softY: touch.y + (height / 2 - touch.y) * spread
    readonly property real softRadius: 1.15 * Math.sqrt(width * width + height * height) * progress
    readonly property real softAlpha: Math.min(Math.min(1, progress / 0.13), 1 - Math.max(0, Math.min(1, (progress - 0.4) / 0.6))) * pressedOpacity * 1.2
    readonly property bool waving: soft ? progress > 0 && progress < 1 : wave.opacity > 0

    Rectangle {
        anchors.fill: parent
        topLeftRadius: root.safeTopLeft
        topRightRadius: root.safeTopRight
        bottomLeftRadius: root.safeBottomLeft
        bottomRightRadius: root.safeBottomRight
        antialiasing: true
        color: root.color
        opacity: {
            if (root.dragged) {
                return M3.stateDragged;
            }
            if (root.pressed && !root.rippleEnabled) {
                return M3.statePressed;
            }
            if (root.focused) {
                return root.focusOpacity;
            }
            return root.hovered ? root.hoverOpacity : 0;
        }
        Behavior on opacity {
            NumberAnimation {
                duration: root.stateDuration
                easing.type: root.stateLinear ? Easing.Linear : Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }
    }

    onPressedChanged: {
        if (!rippleEnabled) {
            return;
        }
        if (soft) {
            if (pressed) {
                softExit.stop();
                touch = pressPoint;
                enteredAt = Date.now();
                softEnter.restart();
            } else if (progress > 0) {
                softExit.wait = Math.max(0, Math.round(450 * M3.motionScale) - (Date.now() - enteredAt));
                softExit.restart();
            }
            return;
        }
        if (pressed) {
            fadeOut.stop();
            const p = pressPoint;
            const dx = Math.max(p.x, width - p.x);
            const dy = Math.max(p.y, height - p.y);
            wave.finalSize = 2 * Math.sqrt(dx * dx + dy * dy);
            wave.cx = p.x;
            wave.cy = p.y;
            grow.restart();
        } else {
            fadeOut.restart();
        }
    }

    Item {
        id: waves
        anchors.fill: parent
        visible: false
        layer.enabled: root.waving

        Shape {
            visible: root.soft && root.waving
            width: 200
            height: 200
            x: root.softX - 100
            y: root.softY - 100
            scale: Math.max(0.0001, root.softRadius * 1.5 / 100)
            opacity: root.softAlpha
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: 100
                    centerY: 100
                    centerRadius: 100
                    focalX: 100
                    focalY: 100
                    GradientStop { position: 0; color: root.color }
                    GradientStop { position: 0.3333; color: root.color }
                    GradientStop { position: 0.4167; color: Qt.alpha(root.color, 0.957) }
                    GradientStop { position: 0.5; color: Qt.alpha(root.color, 0.8438) }
                    GradientStop { position: 0.5833; color: Qt.alpha(root.color, 0.6836) }
                    GradientStop { position: 0.6667; color: Qt.alpha(root.color, 0.5) }
                    GradientStop { position: 0.75; color: Qt.alpha(root.color, 0.3164) }
                    GradientStop { position: 0.8333; color: Qt.alpha(root.color, 0.1562) }
                    GradientStop { position: 0.9167; color: Qt.alpha(root.color, 0.043) }
                    GradientStop { position: 1; color: Qt.alpha(root.color, 0) }
                }
                PathAngleArc {
                    centerX: 100
                    centerY: 100
                    radiusX: 100
                    radiusY: 100
                    sweepAngle: 360
                }
            }
        }

        Rectangle {
            id: wave

            property real finalSize: 0
            property real cx: 0
            property real cy: 0
            property real size: 0

            width: size
            height: size
            radius: size / 2
            x: cx - size / 2
            y: cy - size / 2
            color: root.color
            opacity: 0
        }
    }

    Rectangle {
        id: clipShape
        anchors.fill: parent
        topLeftRadius: root.safeTopLeft
        topRightRadius: root.safeTopRight
        bottomLeftRadius: root.safeBottomLeft
        bottomRightRadius: root.safeBottomRight
        antialiasing: true
        visible: false
        layer.enabled: root.waving
        layer.smooth: true
    }

    MultiEffect {
        anchors.fill: parent
        visible: root.waving
        source: visible ? waves : null
        maskEnabled: true
        maskSource: visible ? clipShape : null
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }

    NumberAnimation {
        id: softEnter
        target: root
        property: "progress"
        from: 0
        to: 0.5
        duration: Math.max(1, Math.round(450 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingLegacy
    }

    SequentialAnimation {
        id: softExit
        property int wait: 0
        PauseAnimation { duration: softExit.wait }
        ScriptAction { script: softEnter.stop() }
        NumberAnimation {
            target: root
            property: "progress"
            to: 1
            duration: Math.max(1, Math.round(375 * M3.motionScale))
        }
        PropertyAction { target: root; property: "progress"; value: 0 }
    }

    ParallelAnimation {
        id: grow
        NumberAnimation {
            target: wave
            property: "size"
            from: wave.finalSize * 0.2
            to: wave.finalSize
            duration: root.growDuration
            easing.type: Easing.Bezier
            easing.bezierCurve: root.growEasing
        }
        NumberAnimation {
            target: wave
            property: "opacity"
            to: root.pressedOpacity
            duration: M3.durationShort2
        }
    }

    SequentialAnimation {
        id: fadeOut
        PauseAnimation {
            duration: grow.running ? M3.durationShort3 : 0
        }
        NumberAnimation {
            target: wave
            property: "opacity"
            to: 0
            duration: M3.durationMedium2
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingStandard
        }
    }
}
