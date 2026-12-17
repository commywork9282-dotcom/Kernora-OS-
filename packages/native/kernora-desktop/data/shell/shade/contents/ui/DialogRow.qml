/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: row

    property string icon
    property string title
    property string subtitle
    property string actionIcon
    property string actionText
    property string mark
    property bool active: false
    property bool busy: false
    property bool waiting: false
    property bool clickable: true
    property bool separated: false
    property int lines: 1
    property int iconSize: 24
    property int iconGap: 16
    property color iconColor: content
    property int startPadding: 20
    property int endPadding: 24
    property string titleRole: "bodyMedium"

    signal clicked()
    signal actionClicked()

    readonly property color content: active ? M3.primaryContainerContent : M3.surfaceContent
    property color supporting: active ? M3.primaryContainerContent : M3.surfaceVariantContent
    readonly property bool hasAction: actionIcon.length > 0

    implicitHeight: Math.max(72, words.height + (lines > 2 ? 24 : 12))
    opacity: enabled ? 1 : 0.38
    activeFocusOnTab: clickable
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: subtitle
    Accessible.onPressAction: if (clickable && !waiting) clicked()
    Keys.onReturnPressed: if (clickable && !waiting) clicked()
    Keys.onSpacePressed: if (clickable && !waiting) clicked()

    Rectangle {
        id: surface
        anchors.fill: parent
        radius: 20
        color: row.waiting ? Qt.alpha(M3.surfaceContent, 0.12) : row.active ? M3.primaryContainer : "transparent"
        Behavior on color { ColorAnimation { duration: M3.durationShort4 } }

        MStateLayer {
            radius: surface.radius
            color: row.content
            hovered: row.clickable && !row.waiting && mouse.containsMouse
            pressed: row.clickable && !row.waiting && mouse.pressed
            focused: row.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: row.clickable && !row.waiting
        cursorShape: Qt.PointingHandCursor
        onClicked: row.clicked()
    }

    MIcon {
        id: glyph
        x: row.startPadding
        anchors.verticalCenter: parent.verticalCenter
        size: row.iconSize
        source: row.icon
        visible: row.icon.length > 0
        color: row.iconColor
    }

    Column {
        id: words
        anchors.left: parent.left
        anchors.leftMargin: glyph.visible ? row.startPadding + row.iconSize + row.iconGap : row.startPadding
        anchors.right: end.left
        anchors.rightMargin: end.width > 0 ? 16 : 0
        anchors.verticalCenter: parent.verticalCenter

        MText {
            width: parent.width
            role: row.titleRole
            text: row.title
            color: row.content
        }
        MText {
            width: parent.width
            visible: text.length > 0
            role: "bodyMedium"
            text: row.subtitle
            color: row.supporting
            wrapMode: row.lines > 1 ? Text.Wrap : Text.NoWrap
            maximumLineCount: row.lines
        }
    }

    Item {
        id: end
        anchors.right: parent.right
        anchors.rightMargin: row.endPadding
        anchors.verticalCenter: parent.verticalCenter
        width: row.busy || row.mark.length > 0 || row.hasAction ? 24 : 0
        height: 24

        MCircularProgress {
            anchors.fill: parent
            anchors.margins: 2
            visible: row.busy
            running: visible
        }
        MIcon {
            anchors.centerIn: parent
            visible: !row.busy && row.mark.length > 0 && !row.hasAction
            size: 24
            source: row.mark
            color: row.supporting
        }
        Rectangle {
            visible: row.separated && row.hasAction && !row.busy
            x: -17
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 38
            color: row.content
        }
        Item {
            id: action
            anchors.centerIn: parent
            width: 40
            height: 40
            visible: row.hasAction && !row.busy
            activeFocusOnTab: visible
            Accessible.role: Accessible.Button
            Accessible.name: row.actionText
            Keys.onReturnPressed: row.actionClicked()
            Keys.onSpacePressed: row.actionClicked()

            MIcon {
                anchors.centerIn: parent
                size: 24
                source: row.actionIcon
                color: row.content
            }
            MStateLayer {
                radius: 20
                color: row.content
                hovered: actionMouse.containsMouse
                pressed: actionMouse.pressed
                focused: action.activeFocus
                pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
            }
            MouseArea {
                id: actionMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: row.actionClicked()
            }
        }
    }
}
