/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

Item {
    id: root

    property bool expanded: false
    property int number: 0
    property bool colorized: false

    signal clicked

    readonly property bool showNumber: number > 1
    readonly property string numberText: number >= 100 ? "99+" : String(number)
    readonly property color colorizedFill: M3.darkScheme.primaryContainer
    readonly property color pillColor: M3.classic
        ? (colorized ? M3.layer(M3.accent1_700, Qt.rgba(1, 1, 1, 1), 0.015)
                     : M3.layer(M3.surfaceContainerHigh, M3.dark ? M3.primaryFixed : M3.primary, 0.12))
        : M3.layer(colorized ? colorizedFill : M3.surfaceContainerHigh, M3.dark ? M3.accent1_100 : M3.accent1_600, M3.dark ? 0.102 : 0.149)
    readonly property color glyphColor: !colorized ? M3.surfaceContent
        : M3.classic ? M3.neutral1_100 : M3.layer(colorizedFill, Qt.rgba(1, 1, 1, 1), 0.9)
    readonly property string expandPath: "M5.41,8.59L4.0,10.0l8.0,8.0 8.0,-8.0 -1.41,-1.41L12.0,15.17z"
    readonly property string collapsePath: "M18.59,15.41L20.0,14.0l-8.0,-8.0 -8.0,8.0 1.41,1.41L12.0,8.83z"

    property real downShown: expanded ? 0 : 1
    property real upShown: expanded ? 1 : 0

    implicitWidth: down.implicitWidth
    implicitHeight: 18

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: expanded ? i18nd("kernora-notifications", "Collapse") : i18nd("kernora-notifications", "Expand")
    Accessible.onPressAction: root.clicked()
    Keys.onSpacePressed: root.clicked()
    Keys.onReturnPressed: root.clicked()

    component Face: Rectangle {
        id: face

        property string path
        readonly property real sidePadding: 5

        width: root.width
        height: root.height
        implicitWidth: Math.max(26, sidePadding + numberLabel.width + 16 + (root.showNumber ? 3 : 5))
        radius: height / 2
        color: root.pillColor
        visible: opacity > 0

        MStateLayer {
            radius: parent.radius
            color: root.glyphColor
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            focused: root.activeFocus
        }

        MText {
            id: numberLabel
            x: face.sidePadding
            width: root.showNumber ? implicitWidth : 0
            height: parent.height
            visible: root.showNumber
            role: "labelSmallEmphasized"
            color: root.glyphColor
            text: root.showNumber ? root.numberText : ""
        }

        Canvas {
            id: glyph
            readonly property color ink: root.glyphColor
            width: 16
            height: 16
            x: root.showNumber ? numberLabel.x + numberLabel.width : (root.width - width) / 2
            anchors.verticalCenter: parent.verticalCenter
            onInkChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                ctx.save();
                ctx.scale(width / 24, height / 24);
                ctx.fillStyle = ink;
                ctx.path = face.path;
                ctx.fill();
                ctx.restore();
            }
        }
    }

    Face {
        id: down
        path: root.expandPath
        opacity: root.downShown
    }

    Face {
        path: root.collapsePath
        opacity: root.upShown
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -8
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
