/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import "impl"

T.Slider {
    id: control

    readonly property real track: M3.classic ? 4 : 16
    readonly property real handleLength: M3.classic ? 20 : 44
    readonly property real handleThickness: M3.classic ? 20 : control.pressed ? 2 : 4
    readonly property real gap: M3.classic ? 0 : 6
    readonly property int stops: control.stepSize > 0 ? Math.round((control.to - control.from) / control.stepSize) + 1 : 0
    readonly property bool showStops: stops > 1 && stops <= 21
    readonly property real length: control.horizontal ? control.availableWidth : control.availableHeight
    readonly property real handleAt: control.visualPosition * (length - 4) + 2

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitHandleWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitHandleHeight + topPadding + bottomPadding)

    padding: 2
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.38

    background: Item {
        x: control.leftPadding
        y: control.topPadding
        implicitWidth: control.horizontal ? 200 : control.handleLength
        implicitHeight: control.horizontal ? control.handleLength : 200
        width: control.availableWidth
        height: control.availableHeight

        readonly property real cross: control.horizontal ? height : width
        readonly property real startEnd: control.horizontal ? control.handleAt - control.gap - control.handleThickness / 2 : control.handleAt - control.gap - control.handleThickness / 2
        readonly property real endStart: control.handleAt + control.gap + control.handleThickness / 2

        Rectangle {
            readonly property real len: control.horizontal
                ? Math.max(0, parent.startEnd)
                : Math.max(0, control.length - parent.endStart)
            x: control.horizontal ? 0 : (parent.width - width) / 2
            y: control.horizontal ? (parent.height - height) / 2 : parent.endStart
            width: control.horizontal ? len : control.track
            height: control.horizontal ? control.track : len
            visible: len > 0.5
            color: M3.classic ? M3.secondary : M3.primary
            radius: M3.classic ? control.track / 2 : 0
            topLeftRadius: M3.classic ? control.track / 2 : control.horizontal ? Math.min(len / 2, control.track / 2) : Math.min(len / 2, 2)
            bottomLeftRadius: M3.classic ? control.track / 2 : Math.min(len / 2, control.track / 2)
            topRightRadius: M3.classic ? control.track / 2 : Math.min(len / 2, 2)
            bottomRightRadius: M3.classic ? control.track / 2 : control.horizontal ? Math.min(len / 2, 2) : Math.min(len / 2, control.track / 2)
        }

        Rectangle {
            readonly property real len: control.horizontal
                ? Math.max(0, control.length - parent.endStart)
                : Math.max(0, parent.startEnd)
            x: control.horizontal ? parent.endStart : (parent.width - width) / 2
            y: control.horizontal ? (parent.height - height) / 2 : 0
            width: control.horizontal ? len : control.track
            height: control.horizontal ? control.track : len
            visible: len > 0.5
            color: M3.classic ? M3.withAlpha(M3.secondary, 0.26) : M3.secondaryContainer
            radius: M3.classic ? control.track / 2 : 0
            topLeftRadius: M3.classic ? control.track / 2 : control.horizontal ? Math.min(len / 2, 2) : Math.min(len / 2, control.track / 2)
            bottomLeftRadius: M3.classic ? control.track / 2 : Math.min(len / 2, 2)
            topRightRadius: M3.classic ? control.track / 2 : Math.min(len / 2, control.track / 2)
            bottomRightRadius: M3.classic ? control.track / 2 : control.horizontal ? Math.min(len / 2, control.track / 2) : Math.min(len / 2, 2)
        }

        Repeater {
            model: control.showStops && !M3.classic ? control.stops : 0

            Rectangle {
                required property int index
                readonly property real fraction: index / (control.stops - 1)
                readonly property real at: Math.min(control.length - control.track / 2,
                                                    Math.max(control.track / 2, (control.horizontal ? fraction : 1 - fraction) * control.length))
                readonly property bool active: control.horizontal ? at < control.handleAt : at > control.handleAt
                x: control.horizontal ? at - 2 : (parent.width - width) / 2
                y: control.horizontal ? (parent.height - height) / 2 : at - 2
                width: 4
                height: 4
                radius: 2
                visible: Math.abs(at - control.handleAt) > control.gap + control.handleThickness / 2 + 4
                color: active ? M3.primaryContent : M3.secondaryContainerContent
            }
        }
    }

    handle: Item {
        x: control.leftPadding + (control.horizontal ? control.handleAt - width / 2 : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : control.handleAt - height / 2)
        implicitWidth: control.horizontal ? (M3.classic ? 20 : 4) : control.handleLength
        implicitHeight: control.horizontal ? control.handleLength : (M3.classic ? 20 : 4)
        width: control.horizontal ? Math.max(control.handleThickness, 4) : control.handleLength
        height: control.horizontal ? control.handleLength : Math.max(control.handleThickness, 4)

        Rectangle {
            visible: M3.classic
            anchors.centerIn: parent
            width: 40
            height: 40
            radius: 20
            color: M3.secondary
            opacity: control.pressed ? M3.statePressed : control.visualFocus ? M3.stateFocus : control.hovered ? M3.stateHover : 0
        }

        Rectangle {
            anchors.centerIn: parent
            width: control.horizontal ? control.handleThickness : control.handleLength
            height: control.horizontal ? control.handleLength : control.handleThickness
            radius: M3.classic ? width / 2 : Math.min(width, height) / 2
            color: M3.classic ? M3.secondary : M3.primary

            Behavior on width {
                enabled: M3.motionScale > 0 && control.horizontal
                NumberAnimation {
                    duration: M3.durationShort3
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
            Behavior on height {
                enabled: M3.motionScale > 0 && !control.horizontal
                NumberAnimation {
                    duration: M3.durationShort3
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: (control.horizontal ? 4 : control.handleLength) + 8
            height: (control.horizontal ? control.handleLength : 4) + 8
            radius: 6
            color: "transparent"
            border.width: 2
            border.color: M3.secondary
            visible: control.visualFocus && !M3.classic
        }

        Rectangle {
            id: bubble

            readonly property bool shown: control.pressed && control.stepSize > 0 && !M3.classic
            visible: opacity > 0
            opacity: shown ? 1 : 0
            scale: shown ? 1 : 0.6
            width: Math.max(48, valueLabel.implicitWidth + 24)
            height: 44
            radius: 22
            color: M3.inverseSurface
            x: control.horizontal ? (parent.width - width) / 2 : -width - 8
            y: control.horizontal ? -height - 4 : (parent.height - height) / 2
            transformOrigin: control.horizontal ? Item.Bottom : Item.Right

            Behavior on opacity {
                enabled: M3.motionScale > 0
                NumberAnimation { duration: M3.durationShort4 }
            }
            Behavior on scale {
                enabled: M3.motionScale > 0
                NumberAnimation {
                    duration: M3.durationMedium1
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }

            MText {
                id: valueLabel
                anchors.centerIn: parent
                role: "labelLarge"
                color: M3.inverseOnSurface
                text: control.stepSize >= 1 ? Math.round(control.value).toLocaleString(Qt.locale(), "f", 0)
                                            : control.value.toLocaleString(Qt.locale(), "f", 1)
            }
        }
    }
}
