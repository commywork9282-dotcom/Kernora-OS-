/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import "m3"

Item {
    id: steps

    property string text
    property string lessText
    property string moreText
    property int last: 6
    property int value: 0
    property var describe: step => String(step)

    readonly property bool pressed: mouse.held
    readonly property color accent: M3.dark ? M3.primaryContainerContent : M3.primary

    signal moved(int step)
    signal finished(int step, bool byButton)

    implicitHeight: 48

    function choose(step: int, byButton: bool): void {
        const next = Math.max(0, Math.min(last, step));
        if (next !== value) {
            value = next;
            moved(next);
        }
        if (byButton) {
            finished(next, true);
        }
    }

    component Sign: Item {
        id: sign

        property string icon
        property string text
        property bool live: true

        signal clicked()

        width: 48
        height: 48
        activeFocusOnTab: live
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: if (live) clicked()
        Keys.onSpacePressed: if (live) clicked()
        Keys.onReturnPressed: if (live) clicked()

        Rectangle {
            anchors.centerIn: parent
            width: 34
            height: 34
            radius: 17
            color: M3.surfaceContent
            opacity: !sign.live ? 0 : signMouse.pressed ? 0.16 : sign.activeFocus ? M3.stateFocus : signMouse.containsMouse ? M3.stateHover : 0
            Behavior on opacity {
                NumberAnimation { duration: Math.round((signMouse.pressed ? 209 : 450) * M3.motionScale) }
            }
        }
        MIcon {
            anchors.centerIn: parent
            size: 24
            source: sign.icon
            color: M3.surfaceContent
        }
        MouseArea {
            id: signMouse
            anchors.fill: parent
            enabled: sign.live
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: sign.clicked()
        }
    }

    Sign {
        icon: "kernora-platform-remove"
        text: steps.lessText
        live: steps.value > 0
        onClicked: steps.choose(steps.value - 1, true)
    }
    Sign {
        anchors.right: parent.right
        icon: "kernora-platform-add"
        text: steps.moreText
        live: steps.value < steps.last
        onClicked: steps.choose(steps.value + 1, true)
    }

    Item {
        id: line

        readonly property real stride: width / steps.last
        readonly property real at: steps.value * stride

        x: 64
        width: parent.width - 128
        height: parent.height
        activeFocusOnTab: true

        Accessible.role: Accessible.Slider
        Accessible.name: steps.text
        Accessible.description: steps.describe(steps.value)
        Accessible.onIncreaseAction: steps.choose(steps.value + 1, true)
        Accessible.onDecreaseAction: steps.choose(steps.value - 1, true)
        Keys.onLeftPressed: steps.choose(steps.value - 1, true)
        Keys.onDownPressed: steps.choose(steps.value - 1, true)
        Keys.onRightPressed: steps.choose(steps.value + 1, true)
        Keys.onUpPressed: steps.choose(steps.value + 1, true)

        Rectangle {
            width: parent.width
            height: 2
            anchors.verticalCenter: parent.verticalCenter
            color: M3.outline
            opacity: M3.dark ? 0.3 : 0.26
        }
        Rectangle {
            width: line.at
            height: 2
            anchors.verticalCenter: parent.verticalCenter
            color: steps.accent
        }
        Repeater {
            model: steps.last + 1
            Rectangle {
                required property int index
                x: index * line.stride - 2
                width: 4
                height: 4
                radius: 2
                anchors.verticalCenter: parent.verticalCenter
                visible: index !== steps.value
                color: M3.surfaceContent
            }
        }
        Rectangle {
            width: 32
            height: 32
            radius: 16
            x: line.at - 16
            anchors.verticalCenter: parent.verticalCenter
            color: M3.surfaceContent
            opacity: steps.pressed ? 0.16 : line.activeFocus ? M3.stateFocus : mouse.containsMouse ? M3.stateHover : 0
            Behavior on opacity {
                NumberAnimation { duration: Math.round((steps.pressed ? 209 : 450) * M3.motionScale) }
            }
        }
        Rectangle {
            width: 12
            height: 12
            radius: 6
            x: line.at - 6
            anchors.verticalCenter: parent.verticalCenter
            color: steps.accent
            scale: steps.pressed ? 1.5 : 1
            Behavior on scale {
                NumberAnimation {
                    duration: Math.round(533 * M3.motionScale)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                }
            }
        }
    }

    MouseArea {
        id: mouse

        property bool held: false

        x: line.x - 16
        width: line.width + 32
        height: parent.height
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.PointingHandCursor

        function follow(at: real): void {
            steps.choose(Math.round((at - 16) / line.stride), false);
        }

        onPressed: event => {
            held = true;
            follow(event.x);
        }
        onPositionChanged: event => {
            if (held) {
                follow(event.x);
            }
        }
        onReleased: {
            held = false;
            steps.finished(steps.value, false);
        }
        onCanceled: {
            held = false;
            steps.finished(steps.value, false);
        }
        onWheel: event => steps.choose(steps.value + (event.angleDelta.y > 0 ? 1 : -1), true)
    }
}
