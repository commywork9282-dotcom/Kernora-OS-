/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Shapes
import org.kernora.m3

Item {
    id: slider

    property real value: 180
    property string name
    readonly property real trackX: 2
    readonly property real trackWidth: Math.max(0, width - 4)
    readonly property real fraction: Math.max(0, Math.min(1, value / 360))
    readonly property real split: trackWidth * fraction
    readonly property bool pressed: mouse.pressed

    signal moved(real value)

    implicitHeight: 48
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: name

    function hueColour(index: int): color {
        return Qt.hsva((((index * 30 - 30) % 360) + 360) % 360 / 360, 0.6, 0.8, 1);
    }

    function segment(x: real, w: real, h: real, start: real, end: real): string {
        const scale = start + end > w ? w / (start + end) : 1;
        const a = start * scale;
        const b = end * scale;
        return "M " + (x + a) + " 0 L " + (x + w - b) + " 0 A " + b + " " + b + " 0 0 1 " + (x + w) + " " + b
            + " L " + (x + w) + " " + (h - b) + " A " + b + " " + b + " 0 0 1 " + (x + w - b) + " " + h
            + " L " + (x + a) + " " + h + " A " + a + " " + a + " 0 0 1 " + x + " " + (h - a)
            + " L " + x + " " + a + " A " + a + " " + a + " 0 0 1 " + (x + a) + " 0 Z";
    }

    function move(to: real): void {
        slider.moved(Math.max(0, Math.min(360, to)));
    }

    function moveTo(x: real): void {
        move(slider.trackWidth > 0 ? (x - slider.trackX) / slider.trackWidth * 360 : 0);
    }

    Keys.onLeftPressed: move(value - 3.6)
    Keys.onRightPressed: move(value + 3.6)
    Keys.onDownPressed: move(value - 3.6)
    Keys.onUpPressed: move(value + 3.6)
    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            move(value + (event.key === Qt.Key_PageUp ? 36 : -36));
            event.accepted = true;
        } else if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
            move(event.key === Qt.Key_Home ? 0 : 360);
            event.accepted = true;
        }
    }

    Shape {
        id: track
        x: slider.trackX
        y: (slider.height - height) / 2
        width: slider.trackWidth
        height: 28
        preferredRendererType: Shape.CurveRenderer

        LinearGradient {
            id: hues
            x1: 0
            y1: 0
            x2: track.width
            y2: 0
            GradientStop { position: 0 / 12; color: slider.hueColour(0) }
            GradientStop { position: 1 / 12; color: slider.hueColour(1) }
            GradientStop { position: 2 / 12; color: slider.hueColour(2) }
            GradientStop { position: 3 / 12; color: slider.hueColour(3) }
            GradientStop { position: 4 / 12; color: slider.hueColour(4) }
            GradientStop { position: 5 / 12; color: slider.hueColour(5) }
            GradientStop { position: 6 / 12; color: slider.hueColour(6) }
            GradientStop { position: 7 / 12; color: slider.hueColour(7) }
            GradientStop { position: 8 / 12; color: slider.hueColour(8) }
            GradientStop { position: 9 / 12; color: slider.hueColour(9) }
            GradientStop { position: 10 / 12; color: slider.hueColour(10) }
            GradientStop { position: 11 / 12; color: slider.hueColour(11) }
            GradientStop { position: 12 / 12; color: slider.hueColour(12) }
        }

        ShapePath {
            strokeColor: "transparent"
            fillGradient: hues
            PathSvg {
                path: slider.split - 6 > 0 ? slider.segment(0, slider.split - 6, track.height, 10.5, 2) : ""
            }
        }
        ShapePath {
            strokeColor: "transparent"
            fillGradient: hues
            PathSvg {
                path: slider.split + 6 < track.width - 6
                      ? slider.segment(slider.split + 6, track.width - slider.split - 6, track.height, 2, 10.5) : ""
            }
        }
    }

    Rectangle {
        x: slider.trackX + slider.split - width / 2
        anchors.verticalCenter: parent.verticalCenter
        width: slider.pressed ? 2 : 4
        height: 44
        radius: width / 2
        color: M3.primary
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        preventStealing: true
        cursorShape: Qt.PointingHandCursor
        onPressed: event => {
            slider.forceActiveFocus(Qt.MouseFocusReason);
            slider.moveTo(event.x);
        }
        onPositionChanged: event => slider.moveTo(event.x)
    }
}
