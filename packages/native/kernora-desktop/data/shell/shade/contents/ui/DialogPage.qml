/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

FocusScope {
    id: page

    property string title
    property string subtitle
    property string progress: ""
    property bool progressRunning: false
    property bool progressRan: false
    property real limit: 800
    property real bodyMargin: 16
    property real bodyGap: 16
    property real bodyMinimum: 0
    property color subtitleColor: M3.surfaceVariantContent
    property string subtitleRole: "brandBodyMedium"
    property real subtitleGap: 4
    property real subtitleShift: 0
    property real footGap: 8
    property real titleHeight: 35
    property real titleScale: 0
    property bool titleCentred: false
    property bool buttons: true
    property string buttonRole: "plainLabelLarge"
    property bool composeButtons: false
    property string confirmText: i18n("Done")
    property string neutralText: ""
    property string secondText: ""
    property bool confirmEnabled: true
    property bool confirmCloses: true
    property bool confirmFirst: false
    property bool bodyStop: false

    default property alias body: column.data

    signal dismissed()
    signal confirmed()
    signal neutralClicked()
    signal secondClicked()

    onProgressRunningChanged: {
        if (progressRunning) {
            progressRan = true;
        }
    }
    Component.onCompleted: {
        if (confirmFirst) {
            actions.parent = staging;
            actions.parent = page;
        }
    }

    readonly property color plateColor: M3.surfaceBright
    readonly property real plateRadius: 28
    property var goBack: null
    property Component cover: null

    function back(): bool {
        return goBack !== null && goBack() === true;
    }

    readonly property real head: header.height
    readonly property real foot: buttons ? footGap + confirm.height + 18 : 0
    readonly property real natural: head + Math.max(column.implicitHeight, bodyMinimum) + foot

    implicitHeight: Math.min(natural, limit)
    height: implicitHeight

    Column {
        id: header
        width: parent.width
        topPadding: 24
        bottomPadding: page.progress === "scan" ? 16 : page.progress === "busy" ? 21 : page.bodyGap

        MText {
            id: titleText
            x: 24
            width: parent.width - 48
            height: implicitHeight * page.titleHeight / 32
            role: "brandHeadlineSmall"
            size: page.titleScale > 0 ? Math.round(M3.scaled(24, page.titleScale)) : 0
            lineHeight: page.titleScale > 0 ? Math.round(M3.scaled(24, page.titleScale) * 4 / 3) : M3.brandHeadlineSmallLineHeight
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            text: page.title
            transform: Translate { y: page.titleCentred ? Math.round((titleText.lineHeight - titleMetrics.height) / 2) : 0 }

            FontMetrics {
                id: titleMetrics
                font: titleText.font
            }
        }
        Item {
            width: 1
            height: page.subtitleGap
            visible: subtitleText.visible
        }
        MText {
            id: subtitleText
            x: 24 + page.subtitleShift
            width: parent.width - 48
            height: implicitHeight + 1
            visible: text.length > 0
            role: page.subtitleRole
            color: page.subtitleColor
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 6
            text: page.subtitle
        }
        Item {
            width: 1
            height: 16
            visible: page.progress.length > 0
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 152
            height: 4
            visible: page.progress === "scan"
            color: M3.surfaceContainerHigh
        }
        DialogProgress {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.progress.length > 0
            running: page.progressRunning
            corner: page.progress === "scan" ? 2 : 0
            rest: page.progress === "scan" && !page.progressRan ? Qt.alpha(M3.outline, M3.dark ? 0.3 : 0.26) : M3.surfaceContainerHigh
        }
    }

    Flickable {
        id: flick
        y: page.head
        width: parent.width
        height: page.height - page.head - page.foot
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: contentHeight > height + 0.5
        interactive: contentHeight > height + 0.5
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            x: page.bodyMargin
            width: flick.width - 2 * page.bodyMargin
        }
    }

    Item {
        x: page.bodyMargin
        y: flick.y
        z: 1
        width: flick.width - 2 * page.bodyMargin
        height: flick.height
        activeFocusOnTab: page.bodyStop

        Rectangle {
            anchors.fill: parent
            color: MShade.ripple
            opacity: parent.activeFocus ? 0.12 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: 80
                }
            }
        }
    }
    Item {
        id: staging
    }
    Row {
        id: actions
        anchors.left: parent.left
        anchors.leftMargin: 24
        y: page.height - 18 - height
        spacing: 8
        visible: page.buttons

        DialogButton {
            role: page.buttonRole
            compose: page.composeButtons
            visible: page.neutralText.length > 0
            text: page.neutralText
            onClicked: page.neutralClicked()
        }
        DialogButton {
            role: page.buttonRole
            compose: page.composeButtons
            visible: page.secondText.length > 0
            text: page.secondText
            onClicked: page.secondClicked()
        }
    }
    DialogButton {
        id: confirm
        role: page.buttonRole
        compose: page.composeButtons
        anchors.right: parent.right
        anchors.rightMargin: 24
        y: page.height - 18 - height
        visible: page.buttons
        filled: true
        text: page.confirmText
        enabled: page.confirmEnabled
        onClicked: {
            page.confirmed();
            if (page.confirmCloses) {
                page.dismissed();
            }
        }
    }
}
