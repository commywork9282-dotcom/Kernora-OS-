/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property bool checked: false
    property string text
    property bool inverted: false
    property var scheme: null

    signal toggled()

    function tone(name: string, fallback: color): var {
        return scheme && scheme[name] ? scheme[name] : fallback;
    }

    function mix(a: color, b: color, t: real): color {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }

    implicitWidth: 52
    implicitHeight: 32
    activeFocusOnTab: true
    opacity: M3.classic && !enabled ? 0.38 : 1

    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onPressAction: toggle()

    function toggle(): void {
        checked = !checked;
        toggled();
    }

    Keys.onSpacePressed: toggle()
    Keys.onReturnPressed: toggle()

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

    onCheckedChanged: if (!mouse.dragging) slideTo(checked ? 1 : 0)
    Component.onCompleted: travelled = checked ? 1 : 0

    NumberAnimation {
        id: travel
        target: root
        property: "travelled"
        duration: M3.durationMedium1
        easing.type: Easing.InOutSine
    }

    readonly property color uncheckedTrack: enabled ? tone("surfaceContainerHighest", M3.surfaceContainerHighest)
        : M3.withAlpha(tone("surfaceContainerHighest", M3.surfaceContainerHighest), 0.12)
    readonly property color checkedTrack: enabled ? tone("primary", M3.primary) : M3.withAlpha(tone("onSurface", M3.surfaceContent), 0.12)
    readonly property color uncheckedThumb: enabled ? tone("outline", M3.outline) : M3.withAlpha(tone("outline", M3.outline), 0.38)
    readonly property color checkedThumb: enabled ? tone("onPrimary", M3.primaryContent) : M3.withAlpha(tone("surface", M3.surface), 0.38)
    readonly property color uncheckedIcon: tone("surfaceContainerHighest", M3.surfaceContainerHighest)
    readonly property color checkedIcon: enabled ? tone("primary", M3.primary) : M3.withAlpha(tone("onSurface", M3.surfaceContent), 0.12)
    readonly property color outlineColour: enabled ? tone("outline", M3.outline) : M3.withAlpha(tone("onSurface", M3.surfaceContent), 0.12)

    Rectangle {
        id: track
        anchors.centerIn: parent
        width: M3.classic ? 34 : root.width
        height: M3.classic ? 14 : root.height
        radius: height / 2
        color: M3.classic
            ? (root.checked ? M3.withAlpha(M3.secondary, 0.5) : M3.withAlpha(M3.surfaceContent, 0.38))
            : root.inverted ? root.tone("onPrimary", M3.primaryContent)
            : root.mix(root.uncheckedTrack, root.checkedTrack, root.position)
        border.width: root.inverted || M3.classic ? 0 : 2
        border.color: M3.withAlpha(root.outlineColour, root.outlineColour.a * (1 - root.position))

        Behavior on color {
            enabled: M3.classic
            ColorAnimation {
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }
    }

    Item {
        id: handleSlot
        readonly property real centerX: track.x + track.height / 2 + root.position * (track.width - track.height)
        x: centerX - width / 2
        anchors.verticalCenter: parent.verticalCenter
        width: 40
        height: 40

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: M3.classic && root.checked ? M3.primary : root.tone("onSurface", M3.surfaceContent)
            opacity: mouse.pressed ? (M3.classic ? M3.statePressed : 0.12)
                   : root.activeFocus ? M3.stateFocus
                   : mouse.containsMouse ? M3.stateHover : 0
            Behavior on opacity {
                NumberAnimation { duration: mouse.pressed ? M3.durationMedium1 : M3.durationLong1 }
            }
        }

        Kirigami.ShadowedRectangle {
            id: handle
            anchors.centerIn: parent
            readonly property real diameter: M3.classic ? 20 : mouse.pressed ? 28 : 24
            width: diameter
            height: diameter
            radius: diameter / 2
            color: M3.classic
                ? (root.checked ? M3.secondary : M3.dark ? "#bdbdbd" : "#fafafa")
                : root.inverted ? root.mix(M3.withAlpha(root.tone("primary", M3.primary), 0.55), root.tone("primary", M3.primary), root.position)
                : root.mix(root.uncheckedThumb, root.checkedThumb, root.position)
            shadow.size: M3.classic ? 3 : 0
            shadow.yOffset: M3.classic ? 1 : 0
            shadow.color: Qt.rgba(0, 0, 0, 0.35)
            Behavior on width {
                NumberAnimation {
                    duration: M3.durationShort2
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
            Behavior on height {
                NumberAnimation {
                    duration: M3.durationShort2
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
            }
            Behavior on color {
                enabled: M3.classic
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
                source: root.checked ? "checkmark" : "window-close"
                color: root.inverted ? root.tone("onPrimary", M3.primaryContent) : root.mix(root.uncheckedIcon, root.checkedIcon, root.position)
                visible: !M3.classic
            }
        }
    }

    MouseArea {
        id: mouse

        property bool dragging: false
        property real pressX: 0
        property real startPosition: 0

        anchors.fill: parent
        anchors.margins: -4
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
            const dx = event.x - pressX;
            if (!dragging && Math.abs(dx) > 4) {
                dragging = true;
            }
            if (dragging) {
                const span = track.width - track.height;
                travel.stop();
                root.travelled = Math.max(0, Math.min(1, startPosition + dx / span));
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
            root.slideTo(root.checked ? 1 : 0);
        }
        onCanceled: {
            dragging = false;
            root.slideTo(root.checked ? 1 : 0);
        }
    }
}
