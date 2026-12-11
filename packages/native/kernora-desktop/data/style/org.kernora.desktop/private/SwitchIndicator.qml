/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import "../impl"

Item {
    id: indicator

    property T.AbstractButton control

    function mix(a: color, b: color, t: real): color {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }

    implicitWidth: 52
    implicitHeight: 32
    opacity: M3.classic && !control.enabled ? M3.stateDisabledContent + 0.1 : 1

    readonly property bool on: control.checked
    readonly property bool live: control.enabled
    property real travelled: 0
    readonly property real position: travelled

    function slideTo(to: real): void {
        travel.stop();
        if (M3.motionScale <= 0) {
            travelled = to;
            return;
        }
        travel.from = travelled;
        travel.to = to;
        travel.start();
    }

    NumberAnimation {
        id: travel
        target: indicator
        property: "travelled"
        duration: M3.durationMedium1
        easing.type: Easing.InOutSine
    }

    Connections {
        target: indicator.control
        function onVisualPositionChanged(): void {
            if (indicator.control.pressed) {
                travel.stop();
                indicator.travelled = indicator.control.visualPosition;
            } else {
                indicator.slideTo(indicator.control.visualPosition);
            }
        }
        function onPressedChanged(): void {
            if (!indicator.control.pressed) {
                indicator.slideTo(indicator.control.visualPosition);
            }
        }
    }
    Component.onCompleted: travelled = control.visualPosition

    readonly property color uncheckedTrack: live ? M3.surfaceContainerHighest : M3.withAlpha(M3.surfaceContainerHighest, 0.12)
    readonly property color checkedTrack: live ? M3.primary : M3.withAlpha(M3.surfaceContent, 0.12)
    readonly property color uncheckedThumb: live ? M3.outline : M3.withAlpha(M3.outline, 0.38)
    readonly property color checkedThumb: live ? M3.primaryContent : M3.withAlpha(M3.surface, 0.38)
    readonly property color checkedIcon: live ? M3.primary : M3.withAlpha(M3.surfaceContent, 0.12)
    readonly property color outlineColour: live ? M3.outline : M3.withAlpha(M3.surfaceContent, 0.12)

    Rectangle {
        id: track

        anchors.centerIn: parent
        width: M3.classic ? 34 : indicator.width
        height: M3.classic ? 14 : indicator.height
        radius: height / 2
        color: M3.classic
            ? (indicator.on ? M3.withAlpha(M3.secondary, 0.5) : M3.withAlpha(M3.surfaceContent, 0.38))
            : indicator.mix(indicator.uncheckedTrack, indicator.checkedTrack, indicator.position)
        border.width: M3.classic ? 0 : 2
        border.color: M3.withAlpha(indicator.outlineColour, indicator.outlineColour.a * (1 - indicator.position))

        Behavior on color {
            enabled: M3.motionScale > 0 && M3.classic
            ColorAnimation {
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }
    }

    Item {
        id: slot

        readonly property real centerX: track.x + track.height / 2 + indicator.position * (track.width - track.height)
        x: centerX - width / 2
        anchors.verticalCenter: parent.verticalCenter
        width: 40
        height: 40

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: M3.classic && indicator.on ? M3.primary : M3.surfaceContent
            opacity: indicator.control.pressed ? (M3.classic ? M3.statePressed : 0.12)
                   : indicator.control.visualFocus ? M3.stateFocus
                   : indicator.control.hovered ? M3.stateHover : 0
            Behavior on opacity {
                enabled: M3.motionScale > 0
                NumberAnimation { duration: indicator.control.pressed ? M3.durationMedium1 : M3.durationLong1 }
            }
        }

        Kirigami.ShadowedRectangle {
            id: handle

            anchors.centerIn: parent
            readonly property real diameter: M3.classic ? 20 : indicator.control.pressed ? 28 : 24
            width: diameter
            height: diameter
            radius: diameter / 2
            shadow.size: M3.classic ? 3 : 0
            shadow.yOffset: M3.classic ? 1 : 0
            shadow.color: Qt.rgba(0, 0, 0, 0.35)
            color: M3.classic
                ? (indicator.on ? M3.secondary : M3.dark ? "#bdbdbd" : "#fafafa")
                : indicator.mix(indicator.uncheckedThumb, indicator.checkedThumb, indicator.position)

            Behavior on width {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationShort2
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
            Behavior on height {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationShort2
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
            Behavior on color {
                enabled: M3.motionScale > 0 && M3.classic
                ColorAnimation { duration: M3.durationShort4 }
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: 16
                height: 16
                roundToIconSize: false
                isMask: true
                animated: false
                smooth: true
                source: indicator.on ? "checkmark" : "window-close"
                color: indicator.mix(M3.surfaceContainerHighest, indicator.checkedIcon, indicator.position)
                visible: !M3.classic
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: height / 2
        color: "transparent"
        border.width: 2
        border.color: M3.secondary
        visible: indicator.control.visualFocus
    }
}
