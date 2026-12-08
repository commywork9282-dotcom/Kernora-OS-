/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

Item {
    id: root

    property bool shown: false
    readonly property bool hovered: mouse.containsMouse

    signal clicked

    readonly property color glyphColor: M3.surfaceContent
    readonly property string closePath: "M12.6667,4.2733L11.7267,3.3333L8,7.06L4.2734,3.3333L3.3334,4.2733L7.06,8L3.3334,11.7267L4.2734,12.6667L8,8.94L11.7267,12.6667L12.6667,11.7267L8.94,8L12.6667,4.2733Z"

    implicitWidth: 18
    implicitHeight: 18
    z: 10

    opacity: shown || mouse.containsMouse ? 1 : 0
    visible: opacity > 0
    Behavior on opacity {
        NumberAnimation {
            duration: M3.durationShort4
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingStandard
        }
    }

    Accessible.role: Accessible.Button
    Accessible.name: i18nd("kernora-notifications", "Dismiss")
    Accessible.onPressAction: root.clicked()

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: M3.layer(M3.surfaceBright, root.glyphColor, mouse.pressed ? 0.15 : mouse.containsMouse ? 0.11 : 0)
    }

    Canvas {
        id: glyph
        x: 2
        y: 2
        width: 14
        height: 14
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            ctx.save();
            ctx.scale(width / 16, height / 16);
            ctx.fillStyle = root.glyphColor;
            ctx.path = root.closePath;
            ctx.fill();
            ctx.restore();
        }
    }

    onGlyphColorChanged: glyph.requestPaint()

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: root.clicked()
    }
}
