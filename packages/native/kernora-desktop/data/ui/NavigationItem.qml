/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kernora.m3

Item {
    id: root

    property string title
    property string subtitle
    property string icon
    property int accent: -1
    property bool current: false
    property Component leading
    property bool card: false
    property bool firstInGroup: true
    property bool lastInGroup: true

    readonly property real outerRadius: M3.classic ? M3.cornerCard : 20
    readonly property real innerRadius: M3.classic ? 0 : 4
    signal clicked()

    width: parent ? parent.width : implicitWidth
    implicitWidth: 300
    implicitHeight: card ? (subtitle.length > 0 ? 72 : 60) : subtitle.length > 0 ? 68 : 56
    activeFocusOnTab: true

    Accessible.role: Accessible.PageTab
    Accessible.name: title
    Accessible.description: subtitle
    Accessible.selected: current
    Accessible.onPressAction: clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()

    MMorph {
        id: selectMorph
        active: root.current
        dampingRatio: M3.springExpressiveDefaultDamping
        response: M3.springExpressiveDefaultResponse
    }

    Rectangle {
        id: cardSurface
        visible: root.card
        anchors.fill: parent
        color: root.current ? M3.secondaryContainer : M3.surfaceContainer
        topLeftRadius: root.firstInGroup ? root.outerRadius : root.innerRadius
        topRightRadius: root.firstInGroup ? root.outerRadius : root.innerRadius
        bottomLeftRadius: root.lastInGroup ? root.outerRadius : root.innerRadius
        bottomRightRadius: root.lastInGroup ? root.outerRadius : root.innerRadius
        Behavior on color {
            enabled: M3.motionScale > 0
            ColorAnimation {
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }
    }
    Rectangle {
        visible: !root.card
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        width: M3.classic ? parent.width : Math.max(0, Math.min(parent.width, height + (parent.width - height) * selectMorph.value))
        radius: M3.radius("indicator", height)
        color: M3.secondaryContainer
        opacity: M3.classic ? (root.current ? 1 : 0) : Math.max(0, Math.min(1, selectMorph.value * 2.5))
        Behavior on opacity {
            enabled: M3.classic
            NumberAnimation { duration: M3.durationShort4; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
        }
    }

    Rectangle {
        id: pill
        anchors.fill: parent
        radius: M3.radius("indicator", height)
        color: "transparent"
        MStateLayer {
            radius: pill.radius
            topLeftRadius: root.card ? cardSurface.topLeftRadius : pill.radius
            topRightRadius: root.card ? cardSurface.topRightRadius : pill.radius
            bottomLeftRadius: root.card ? cardSurface.bottomLeftRadius : pill.radius
            bottomRightRadius: root.card ? cardSurface.bottomRightRadius : pill.radius
            color: root.current ? M3.secondaryContainerContent : M3.surfaceContent
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            focused: root.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.card ? 16 : 12
        anchors.rightMargin: 16
        spacing: root.card ? 16 : 14

        Loader {
            active: root.leading !== null || root.icon.length > 0
            visible: active
            sourceComponent: root.leading !== null ? root.leading : iconComponent
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            MText {
                Layout.fillWidth: true
                role: root.current ? "bodyLargeEmphasized" : "bodyLarge"
                text: root.title
                color: root.current ? M3.secondaryContainerContent : M3.surfaceContent
            }
            MText {
                Layout.fillWidth: true
                role: "bodySmall"
                text: root.subtitle
                visible: text.length > 0
                color: root.current ? M3.secondaryContainerContent : M3.surfaceVariantContent
                opacity: root.current ? 0.8 : 1
            }
        }
    }

    Component {
        id: iconComponent
        IconCircle {
            size: root.card ? 40 : 36
            icon: root.icon
            accent: root.accent
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
