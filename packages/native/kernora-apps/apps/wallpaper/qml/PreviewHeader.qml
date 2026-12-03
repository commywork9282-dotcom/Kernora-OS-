/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.kernora.m3

Item {
    id: header

    property string screen: "lock"
    property bool focused: false
    property color background: M3.surfaceContainer
    property url lockImage
    property url homeImage
    property url lockScene
    property url homeScene
    property bool dark: M3.dark
    property var swatch: ({})
    property string iconStyle: ""
    property string iconShape: "circle"
    property var clock: null

    signal choose(string screen)
    signal lockClicked()
    signal homeClicked()

    readonly property real tabsHeight: 48 + 12
    readonly property real aspect: Screen.width / Math.max(1, Screen.height)
    readonly property real cardHeight: height - 12 - tabsHeight
    readonly property real cardWidth: Math.min(cardHeight * aspect, width - 96)
    readonly property real centreX: (width - cardWidth) / 2
    readonly property real lockX: screen === "lock" ? centreX : centreX - cardWidth - 16
    readonly property real homeX: screen === "home" ? centreX : centreX + cardWidth + 16

    implicitHeight: 530
    clip: true

    component Fade: NumberAnimation {
        duration: M3.durationMedium2
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingStandard
    }

    component Tab: Item {
        id: tab

        property string text
        property bool chosen: false

        signal clicked()

        width: Math.max(96, label.implicitWidth + 24)
        height: 48
        activeFocusOnTab: !header.focused
        Accessible.role: Accessible.PageTab
        Accessible.name: text
        Accessible.selected: chosen
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()

        MText {
            id: label
            anchors.centerIn: parent
            role: "bodyLarge"
            color: M3.surfaceContent
            opacity: tab.chosen ? 1 : 0.4
            text: tab.text
            Behavior on opacity { Fade {} }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: tab.clicked()
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 8
        opacity: header.focused ? 0 : 1
        visible: opacity > 0

        Behavior on opacity { Fade {} }

        Tab {
            text: i18n("Lock screen")
            chosen: header.screen === "lock"
            onClicked: header.choose("lock")
        }
        Tab {
            text: i18n("Home screen")
            chosen: header.screen === "home"
            onClicked: header.choose("home")
        }
    }

    component Card: Item {
        id: card

        property bool chosen: false
        property alias content: holder.data

        signal clicked()

        y: header.tabsHeight
        width: header.cardWidth
        height: header.cardHeight
        opacity: header.focused && !chosen ? 0 : 1
        visible: opacity > 0

        Behavior on x {
            NumberAnimation { duration: M3.durationLong2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
        }
        Behavior on opacity { Fade {} }

        Item {
            id: holder
            anchors.fill: parent
        }
        Rectangle {
            anchors.fill: parent
            radius: 16
            color: header.background
            opacity: card.chosen ? 0 : 0.6
            Behavior on opacity { Fade {} }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: card.clicked()
        }
    }

    Card {
        x: header.lockX
        chosen: header.screen === "lock"
        onClicked: chosen ? header.lockClicked() : header.choose("lock")
        content: LockPreview {
            anchors.fill: parent
            image: header.lockImage
            scene: header.lockScene
            clock: header.clock
        }
    }

    Card {
        x: header.homeX
        chosen: header.screen === "home"
        onClicked: chosen ? header.homeClicked() : header.choose("home")
        content: HomePreview {
            anchors.fill: parent
            image: header.homeImage
            scene: header.homeScene
            dark: header.dark
            swatch: header.swatch
            iconStyle: header.iconStyle
            iconShape: header.iconShape
        }
    }
}
