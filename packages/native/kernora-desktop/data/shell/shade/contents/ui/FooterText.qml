/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: chip

    property string icon
    property string text
    property bool actionable: false
    property real room: 0

    readonly property bool present: text.length > 0
    readonly property real shapeRadius: shape.radius
    readonly property color shapeColor: MShade.tile
    property bool bare: false

    property string shownIcon
    property string shownText
    property bool shownChevron: false

    signal clicked()

    function adopt(): void {
        shownIcon = icon;
        shownText = text;
        shownChevron = actionable;
    }

    function change(): void {
        if (!present || text === shownText) {
            return;
        }
        if (presence.value < 0.01 || M3.motionScale <= 0) {
            adopt();
            content.opacity = 1;
            return;
        }
        swap.restart();
    }

    width: stretch.value
    height: 40
    visible: presence.value > 0.01
    activeFocusOnTab: visible && present && actionable
    Accessible.role: actionable ? Accessible.Button : Accessible.StaticText
    Accessible.name: text
    Keys.onReturnPressed: if (actionable) clicked()
    Keys.onSpacePressed: if (actionable) clicked()

    onTextChanged: Qt.callLater(change)
    onRoomChanged: {
        if (presence.value < 0.01) {
            stretch.jumpTo(room);
        } else {
            stretch.animateTo(room);
        }
    }
    Component.onCompleted: {
        adopt();
        stretch.jumpTo(room);
    }

    MMorph {
        id: presence
        active: chip.present
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
    }
    MSpring {
        id: stretch
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
    }
    SequentialAnimation {
        id: swap
        NumberAnimation { target: content; property: "opacity"; to: 0; duration: Math.round(83 * M3.motionScale) }
        ScriptAction { script: chip.adopt() }
        NumberAnimation { target: content; property: "opacity"; to: 1; duration: Math.round(83 * M3.motionScale) }
    }

    Rectangle {
        id: shape
        width: parent.width
        height: 40 * (0.2 + 0.8 * Math.min(1, presence.value))
        radius: height / 2
        color: chip.bare ? "transparent" : chip.shapeColor
        opacity: Math.min(1, presence.value)
        clip: true

        Item {
            id: content
            anchors.fill: parent

            MIcon {
                x: 20
                anchors.verticalCenter: parent.verticalCenter
                size: 20
                source: chip.shownIcon
                color: M3.surfaceContent
            }
            MText {
                x: 52
                width: parent.width - x - (chip.shownChevron ? 48 : 20)
                anchors.verticalCenter: parent.verticalCenter
                role: "labelLarge"
                text: chip.shownText
            }
            MIcon {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                size: 20
                visible: chip.shownChevron
                source: "arrow-right"
                color: M3.surfaceContent
            }
        }
        MStateLayer {
            visible: !chip.bare
            radius: shape.radius
            color: M3.surfaceContent
            pressedOpacity: 0.15
            hovered: pointer.containsMouse
            pressed: pointer.pressed
            focused: chip.activeFocus
            pressPoint: Qt.point(pointer.mouseX, pointer.mouseY)
        }
    }
    MFocusRing {
        corner: 20
    }
    MouseArea {
        id: pointer
        anchors.fill: parent
        enabled: chip.present && chip.actionable
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.clicked()
    }
}
