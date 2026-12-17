/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import "m3"

Item {
    id: root

    property bool checked: false
    property string text
    property real position: 0
    readonly property real travel: width - 28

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

    Rectangle {
        id: halo
        width: 40
        height: 40
        radius: 20
        x: thumb.x + thumb.width / 2 - width / 2
        anchors.verticalCenter: parent.verticalCenter
        color: M3.surfaceContent
        opacity: mouse.pressed ? 0.16 : root.activeFocus ? M3.stateFocus : mouse.containsMouse ? M3.stateHover : 0
        Behavior on opacity {
            NumberAnimation { duration: Math.round((mouse.pressed ? 209 : 450) * M3.motionScale) }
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
