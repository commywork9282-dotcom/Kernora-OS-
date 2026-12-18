/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes
import "m3"

Item {
    id: root

    property bool checked: false
    property string text
    property real position: 0
    readonly property real travel: width - 28
    readonly property color halo: checked && enabled ? M3.dark ? M3.accent1_100 : M3.accent1_600 : MShade.ripple

    signal toggled()

    implicitWidth: 52
    implicitHeight: 28
    opacity: enabled ? 1 : M3.dark ? 0.3 : 0.26
    activeFocusOnTab: true

    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onPressAction: toggle()
    Keys.onSpacePressed: toggle()
    Keys.onReturnPressed: toggle()

    function toggle(): void {
        checked = !checked;
        toggled();
    }

    function slide(): void {
        sliding.stop();
        const to = checked ? 1 : 0;
        if (M3.motionScale <= 0 || !visible) {
            position = to;
            return;
        }
        sliding.from = position;
        sliding.to = to;
        sliding.start();
    }

    onCheckedChanged: {
        if (!mouse.dragging) {
            slide();
        }
    }
    Component.onCompleted: position = checked ? 1 : 0

    NumberAnimation {
        id: sliding
        target: root
        property: "position"
        duration: Math.round(250 * M3.motionScale)
        easing.type: Easing.InOutSine
    }

    Item {
        id: halo
        width: 40
        height: 40
        x: thumb.x + thumb.width / 2 - width / 2
        anchors.verticalCenter: parent.verticalCenter

        Rectangle {
            anchors.fill: parent
            radius: 20
            color: root.halo
            opacity: root.activeFocus ? 0.12 : mouse.containsMouse ? 0.04 : 0
            Behavior on opacity {
                NumberAnimation { duration: Math.round(80 * M3.motionScale) }
            }
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            opacity: mouse.pressed ? 0.167 : 0
            Behavior on opacity {
                NumberAnimation { duration: Math.round((mouse.pressed ? 209 : 450) * M3.motionScale) }
            }

            ShapePath {
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: 20
                    centerY: 20
                    centerRadius: 37
                    focalX: 20
                    focalY: 20
                    GradientStop { position: 0; color: root.halo }
                    GradientStop { position: 0.3333; color: root.halo }
                    GradientStop { position: 0.4167; color: Qt.alpha(root.halo, 0.957) }
                    GradientStop { position: 0.5; color: Qt.alpha(root.halo, 0.8438) }
                    GradientStop { position: 0.5833; color: Qt.alpha(root.halo, 0.6836) }
                    GradientStop { position: 0.6667; color: Qt.alpha(root.halo, 0.5) }
                }
                PathAngleArc {
                    centerX: 20
                    centerY: 20
                    radiusX: 20
                    radiusY: 20
                    sweepAngle: 360
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked && root.enabled ? M3.primary : M3.surfaceContainerHighest
        border.width: root.checked && root.enabled ? 0 : 2
        border.color: M3.outline
    }

    Rectangle {
        id: thumb
        width: 20
        height: 20
        radius: 10
        x: 4 + root.position * root.travel
        anchors.verticalCenter: parent.verticalCenter
        color: root.checked && root.enabled ? M3.primaryContent : M3.outline
    }

    MouseArea {
        id: mouse

        property bool dragging: false
        property real pressX: 0
        property real startPosition: 0

        anchors.fill: parent
        anchors.topMargin: -10
        anchors.bottomMargin: -10
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        preventStealing: dragging

        onPressed: event => {
            pressX = event.x;
            startPosition = root.position;
            dragging = false;
        }
        onPositionChanged: event => {
            if (!pressed) {
                return;
            }
            const distance = event.x - pressX;
            if (!dragging && Math.abs(distance) > 8) {
                dragging = true;
            }
            if (dragging) {
                sliding.stop();
                root.position = Math.max(0, Math.min(1, startPosition + distance / root.travel));
            }
        }
        onReleased: {
            if (!dragging) {
                root.toggle();
                return;
            }
            dragging = false;
            const wanted = root.position > 0.5;
            if (wanted !== root.checked) {
                root.checked = wanted;
                root.toggled();
            }
            root.slide();
        }
        onCanceled: {
            dragging = false;
            root.slide();
        }
    }
}
