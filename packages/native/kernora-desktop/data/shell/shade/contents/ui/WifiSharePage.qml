/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtCore
import "m3"
import "QrMatrix.js" as QrMatrix

FocusScope {
    id: page

    property string network
    property string password
    property string content
    property real topInset: 24

    signal backRequested()
    signal fileShared(string path)

    readonly property color background: M3.dark ? M3.activePalette.neutral1_900 : M3.activePalette.neutral1_50

    function sendCode(): void {
        const folder = String(StandardPaths.writableLocation(StandardPaths.RuntimeLocation)).replace(/^file:\/\//, "");
        const path = folder + "/Wi-Fi " + network.replace(/[\/\\\x00-\x1f]/g, "_") + ".png";
        if (picture.save(path)) {
            page.fileShared(path);
        }
    }

    Item {
        width: 1
        height: 1
        clip: true
        z: -1

        PlainCode {
            id: picture
            width: 720
            height: 720
            matrix: QrMatrix.encode(page.content)
        }
    }

    Item {
        id: back
        x: 20
        y: page.topInset + 8
        width: 48
        height: 48
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: i18n("Back")
        Accessible.onPressAction: page.backRequested()
        Keys.onSpacePressed: page.backRequested()
        Keys.onReturnPressed: page.backRequested()
        Keys.onEnterPressed: page.backRequested()

        Rectangle {
            id: backShape
            anchors.centerIn: parent
            width: 40
            height: 40
            radius: 20 - 8 * backMorph.value
            color: M3.surfaceContainerHigh

            MMorph {
                id: backMorph
                active: backMouse.pressed
            }
            MIcon {
                anchors.centerIn: parent
                size: 24
                source: "go-previous"
                color: M3.surfaceContent
            }
            MStateLayer {
                radius: backShape.radius
                color: M3.surfaceContent
                hovered: backMouse.containsMouse
                pressed: backMouse.pressed
                focused: back.activeFocus
                pressPoint: Qt.point(backMouse.mouseX, backMouse.mouseY)
            }
            MouseArea {
                id: backMouse
                anchors.fill: parent
                anchors.margins: -4
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: page.backRequested()
            }
        }
    }

    MIcon {
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.topInset + 8
        size: 48
        source: "kernora-qr-code"
        color: M3.primary
    }

    MText {
        id: title
        x: 24
        y: page.topInset + 80
        width: parent.width - 48
        role: "headlineLargeEmphasized"
        lineHeight: Math.round(M3.sp(32) * 44 / 32)
        wrapMode: Text.Wrap
        maximumLineCount: 3
        text: i18n("Share Wi‑Fi")
    }

    MText {
        id: summary
        x: 48
        y: title.y + title.height + 16
        width: parent.width - 96
        role: "bodyMedium"
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 4
        text: page.password.length > 0 ? i18n("Scan this QR code with another device to join “%1”", page.network) : i18n("Scan this QR code to connect to “%1”", page.network)
    }

    Item {
        id: rest
        y: summary.y + summary.height
        width: parent.width
        height: Math.max(body.height, parent.height - y - 16)

        Column {
            id: body
            anchors.centerIn: parent
            width: parent.width

            MaterialCode {
                anchors.horizontalCenter: parent.horizontalCenter
                content: page.content
            }
            Item {
                width: 1
                height: 12
            }
            TextEdit {
                id: secret
                x: 24
                width: parent.width - 48
                height: Math.max(48, contentHeight)
                visible: page.password.length > 0
                readOnly: true
                selectByMouse: true
                activeFocusOnTab: true
                horizontalAlignment: TextEdit.AlignHCenter
                verticalAlignment: TextEdit.AlignVCenter
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                font.family: "monospace"
                font.pixelSize: Math.round(M3.sp(14))
                color: M3.surfaceVariantContent
                selectionColor: M3.primary
                selectedTextColor: M3.primaryContent
                text: i18n("Wi‑Fi password: %1", page.password)
                Accessible.role: Accessible.StaticText
                Accessible.name: text

                HoverHandler { cursorShape: Qt.IBeamCursor }
            }
            Item {
                width: 1
                height: 12
                visible: secret.visible
            }
            Item {
                id: share
                anchors.horizontalCenter: parent.horizontalCenter
                width: shareRow.width + 24
                height: 48
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: i18n("Quick Share")
                Accessible.onPressAction: page.sendCode()
                Keys.onSpacePressed: page.sendCode()
                Keys.onReturnPressed: page.sendCode()
                Keys.onEnterPressed: page.sendCode()

                Rectangle {
                    y: 8
                    width: parent.width
                    height: 32
                    radius: 8
                    color: "transparent"
                    border.width: 1
                    border.color: M3.primaryContainer

                    Row {
                        id: shareRow
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        MIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            size: 18
                            source: "kernora-quickshare"
                            color: M3.surfaceContent
                        }
                        MText {
                            anchors.verticalCenter: parent.verticalCenter
                            role: "labelMedium"
                            text: i18n("Quick Share")
                        }
                    }
                    MStateLayer {
                        radius: 8
                        color: M3.surfaceContent
                        hovered: shareMouse.containsMouse
                        pressed: shareMouse.pressed
                        focused: share.activeFocus
                        pressPoint: Qt.point(shareMouse.mouseX, shareMouse.mouseY)
                    }
                }
                MouseArea {
                    id: shareMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: page.sendCode()
                }
            }
        }
    }
}
