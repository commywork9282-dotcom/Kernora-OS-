/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.kernora.m3

FocusScope {
    id: view

    property var item: null
    property real speed: 1
    property real phase: 0.35
    property var clock: null
    property alias page: pager.currentIndex
    property bool animating: visible

    signal showInfo()
    signal customize()

    readonly property bool live: !!(item && item.scene)
    readonly property real aspect: Screen.width / Math.max(1, Screen.height)

    NumberAnimation on phase {
        running: view.live && view.animating && M3.motionScale > 0
        from: 0.35
        to: 1.35
        duration: 240000 / Math.max(0.1, view.speed)
        loops: Animation.Infinite
    }

    Keys.onLeftPressed: pager.currentIndex = 0
    Keys.onRightPressed: pager.currentIndex = 1

    component ActionButton: Rectangle {
        id: action

        property string icon
        property string name

        signal clicked()

        width: 56
        height: 56
        radius: 28
        color: M3.surfaceContainerHighest
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: name
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()

        MIcon {
            anchors.centerIn: parent
            size: 24
            source: action.icon
            color: M3.primary
        }
        MStateLayer {
            radius: 28
            color: M3.primary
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
            onClicked: action.clicked()
        }
    }

    ListView {
        id: pager

        readonly property real availableWidth: width - 96
        readonly property real availableHeight: height - 16
        readonly property bool fillHeight: availableWidth / Math.max(1, availableHeight) > view.aspect
        readonly property real pageWidth: fillHeight ? availableHeight * view.aspect : availableWidth
        readonly property real pageHeight: fillHeight ? availableHeight : availableWidth / view.aspect

        y: 12
        width: view.width
        height: view.height - 12 - 12 - actions.height
        orientation: ListView.Horizontal
        spacing: 12
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: (width - pageWidth) / 2
        preferredHighlightEnd: (width + pageWidth) / 2
        highlightMoveDuration: M3.durationLong2
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: 2

        delegate: Item {
            id: page

            required property int index

            width: pager.pageWidth
            height: pager.height
            Accessible.role: Accessible.Button
            Accessible.name: index === 0 ? i18n("Lock screen") : i18n("Home screen")

            Loader {
                anchors.centerIn: parent
                width: pager.pageWidth
                height: pager.pageHeight
                sourceComponent: page.index === 0 ? lockPage : homePage
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: pager.currentIndex === page.index ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: pager.currentIndex = page.index
            }
        }
    }

    Component {
        id: lockPage

        LockPreview {
            radius: Math.min(width, height) * 0.1
            image: view.item && !view.live ? view.item.image : ""
            scene: view.live ? view.item.scene : ""
            phase: view.phase
            clock: view.clock
        }
    }

    Component {
        id: homePage

        HomePreview {
            radius: Math.min(width, height) * 0.1
            image: view.item && !view.live ? view.item.image : ""
            scene: view.live ? view.item.scene : ""
            phase: view.phase
        }
    }

    Item {
        id: actions
        anchors.bottom: parent.bottom
        width: parent.width
        height: 12 + 56 + 20

        Row {
            y: 12
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

            ActionButton {
                icon: "kernora-app-info"
                name: i18n("Info")
                onClicked: view.showInfo()
            }
            ActionButton {
                visible: view.live
                icon: "configure-toolbars"
                name: i18n("Customize")
                onClicked: view.customize()
            }
        }
    }
}
