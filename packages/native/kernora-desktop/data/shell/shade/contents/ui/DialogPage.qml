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
    property bool progressShown: false
    property bool progressRunning: false
    property real limit: 800
    property real bodyMargin: 16
    property real bodyGap: 16
    property real bodyMinimum: 0
    property color subtitleColor: M3.surfaceVariantContent
    property string confirmText: i18n("Done")
    property string neutralText: ""
    property string secondText: ""
    property bool confirmEnabled: true
    property bool confirmCloses: true

    default property alias body: column.data

    signal dismissed()
    signal confirmed()
    signal neutralClicked()
    signal secondClicked()

    property var goBack: null
    property Component cover: null

    function back(): bool {
        return goBack !== null && goBack() === true;
    }

    readonly property real head: header.height
    readonly property real foot: 8 + 48 + 18
    readonly property real natural: head + Math.max(column.implicitHeight, bodyMinimum) + foot

    implicitHeight: Math.min(natural, limit)
    height: implicitHeight

    Column {
        id: header
        width: parent.width
        topPadding: 24
        bottomPadding: page.progressShown ? 16 : page.bodyGap

        MText {
            x: 24
            width: parent.width - 48
            role: "headlineSmall"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            text: page.title
        }
        Item {
            width: 1
            height: 4
            visible: subtitleText.visible
        }
        MText {
            id: subtitleText
            x: 24
            width: parent.width - 48
            visible: text.length > 0
            role: "bodyMedium"
            color: page.subtitleColor
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 6
            text: page.subtitle
        }
        Item {
            width: 1
            height: 16
            visible: page.progressShown
        }
        Item {
            width: parent.width
            height: 4
            visible: page.progressShown

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 152
                height: 4
                radius: 2
                color: M3.surfaceContainerHigh
                visible: !page.progressRunning
            }
            MLinearProgress {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 152
                height: 4
                wavy: false
                indeterminate: true
                trackColor: M3.surfaceContainerHigh
                visible: page.progressRunning
            }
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

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 24
        y: page.height - 18 - 48
        spacing: 8

        DialogButton {
            visible: page.neutralText.length > 0
            text: page.neutralText
            onClicked: page.neutralClicked()
        }
        DialogButton {
            visible: page.secondText.length > 0
            text: page.secondText
            onClicked: page.secondClicked()
        }
    }
    DialogButton {
        anchors.right: parent.right
        anchors.rightMargin: 24
        y: page.height - 18 - 48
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
