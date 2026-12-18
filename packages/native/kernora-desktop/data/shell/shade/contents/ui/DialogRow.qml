/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: row

    property string icon
    property int wifiLevel: -1
    property bool wifiError: false
    property string title
    property string subtitle
    property string mark
    property color markColor: content
    property string actionIcon
    property string actionText
    property bool active: false
    property bool busy: false
    property bool waiting: false
    property bool clickable: true
    property bool inert: false
    property int lines: 1
    property real minHeight: 72
    property int iconSize: 24
    property int iconGap: 16
    property color iconColor: content
    property color iconFill: "transparent"
    property int iconInset: 0
    property int startPadding: 20
    property int endPadding: 24
    property int textEnd: 37
    property string titleRole: "brandBodyMedium"

    signal clicked()
    signal actionClicked()

    readonly property color content: active ? M3.primaryContainerContent : M3.surfaceContent
    property color supporting: active ? M3.primaryContainerContent : M3.surfaceVariantContent
    readonly property bool split: actionIcon.length > 0
    readonly property bool usable: clickable && !waiting && !inert
    readonly property real radius: 28
    readonly property real guide: startPadding + (width - startPadding) * 0.8

    implicitHeight: Math.max(minHeight, words.height)
    opacity: enabled ? 1 : 0.38
    activeFocusOnTab: clickable && !inert
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: subtitle
    Accessible.onPressAction: if (usable) clicked()
    Keys.onReturnPressed: if (usable) clicked()
    Keys.onSpacePressed: if (usable) clicked()

    Rectangle {
        anchors.fill: parent
        radius: row.radius
        color: row.waiting ? Qt.alpha(MShade.ripple, 0.2) : row.active ? M3.primaryContainer : "transparent"
    }
    MStateLayer {
        radius: row.radius
        color: MShade.ripple
        pressedOpacity: 0.167
        hoverOpacity: 0.04
        focusOpacity: 0.12
        stateDuration: 80
        stateLinear: true
        hovered: row.usable && mouse.containsMouse
        pressed: row.usable && mouse.pressed
        focused: row.activeFocus
        pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: row.usable
        cursorShape: Qt.PointingHandCursor
        onClicked: row.clicked()
    }

    Rectangle {
        x: row.startPadding
        anchors.verticalCenter: parent.verticalCenter
        width: row.iconSize
        height: row.iconSize
        radius: row.iconSize / 2
        visible: glyph.visible && row.iconFill.a > 0
        color: row.iconFill
    }
    MIcon {
        id: glyph
        x: row.startPadding + row.iconInset
        anchors.verticalCenter: parent.verticalCenter
        size: row.iconSize - 2 * row.iconInset
        source: row.icon
        visible: row.icon.length > 0
        color: row.iconColor
    }
    WifiSignal {
        x: row.startPadding
        anchors.verticalCenter: parent.verticalCenter
        box: row.iconSize
        visible: row.wifiLevel >= 0
        level: Math.max(0, row.wifiLevel)
        error: row.wifiError
        color: row.iconColor
    }

    Column {
        id: words
        x: glyph.visible || row.wifiLevel >= 0 ? row.startPadding + row.iconSize + row.iconGap : row.startPadding
        width: (row.split ? row.guide - 10 : row.width - row.endPadding - (end.visible ? end.width : 0) - row.textEnd) - x
        anchors.verticalCenter: parent.verticalCenter

        MText {
            width: parent.width
            height: implicitHeight + (row.titleRole === "brandBodyLarge" ? 0 : 1)
            role: row.titleRole
            text: row.title
            color: row.content
        }
        MText {
            width: parent.width
            height: implicitHeight + 1
            visible: text.length > 0
            role: "brandBodyMedium"
            text: row.subtitle
            color: row.supporting
            wrapMode: row.lines > 1 ? Text.Wrap : Text.NoWrap
            maximumLineCount: row.lines
        }
    }

    Item {
        id: end
        x: row.width - row.endPadding - width
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        visible: row.busy || row.mark.length > 0

        MCircularProgress {
            anchors.fill: parent
            anchors.margins: 2
            visible: row.busy
            running: visible
        }
        MIcon {
            visible: !row.busy
            size: 24
            source: row.mark
            color: row.markColor
        }
    }

    Rectangle {
        visible: row.split
        x: row.guide
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 38
        color: row.content
    }
    Item {
        id: action
        x: row.guide + 1
        width: row.width - x
        height: row.height
        visible: row.split
        activeFocusOnTab: visible && !row.inert
        Accessible.role: Accessible.Button
        Accessible.name: row.actionText
        Keys.onReturnPressed: row.actionClicked()
        Keys.onSpacePressed: row.actionClicked()

        MStateLayer {
            color: MShade.ripple
            pressedOpacity: 0.167
            hoverOpacity: 0.04
            focusOpacity: 0.12
            stateDuration: 80
            stateLinear: true
            hovered: actionMouse.containsMouse
            pressed: actionMouse.pressed
            focused: action.activeFocus
            pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
        }
        MIcon {
            x: parent.width - row.endPadding - width
            anchors.verticalCenter: parent.verticalCenter
            size: 24
            source: row.actionIcon
            color: row.content
        }
        MouseArea {
            id: actionMouse
            anchors.fill: parent
            enabled: !row.inert
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: row.actionClicked()
        }
    }
}
