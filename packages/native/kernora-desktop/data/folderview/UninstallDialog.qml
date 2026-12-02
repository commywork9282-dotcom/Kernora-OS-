/*
    SPDX-FileCopyrightText: 2023-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import org.kde.kirigami as Kirigami
import org.kernora.m3

FocusScope {
    id: dialog

    property Item stage: null
    property string appName: ""
    property var appIcon: ""
    property var alsoRemoved: []
    property bool shown: false
    property bool decided: false

    signal confirmed()
    signal cancelled()

    parent: stage
    anchors.fill: parent
    z: 1000
    visible: shown || exit.running

    function motionMs(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function open(name: string, icon: var, also: var): void {
        exit.stop();
        dialog.appName = name;
        dialog.appIcon = icon;
        dialog.alsoRemoved = Array.isArray(also) ? also : [];
        dialog.decided = false;
        dialog.shown = true;
        card.opacity = 0;
        card.scale = 0.8;
        scrim.opacity = 0;
        enter.restart();
        dialog.forceActiveFocus();
    }

    function close(accept: bool): void {
        if (!dialog.shown || dialog.decided) {
            return;
        }
        dialog.decided = true;
        enter.stop();
        dialog.shown = false;
        exit.restart();
        if (accept) {
            dialog.confirmed();
        } else {
            dialog.cancelled();
        }
    }

    Keys.onEscapePressed: dialog.close(false)
    Keys.onBackPressed: dialog.close(false)

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: M3.scrim
        opacity: 0

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onClicked: dialog.close(false)
            onWheel: wheel => wheel.accepted = true
        }
    }

    Rectangle {
        id: card

        readonly property real pad: 24

        x: Math.round((dialog.width - width) / 2)
        y: Math.round((dialog.height - height) / 2)
        width: Math.min(560, Math.max(280, dialog.width - 48))
        height: column.implicitHeight
        radius: 28
        color: M3.surfaceContainerHigh
        antialiasing: true
        transformOrigin: Item.Center
        opacity: 0

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }

        Column {
            id: column
            width: parent.width
            topPadding: 18
            bottomPadding: 20

            MText {
                x: card.pad
                width: card.width - 2 * card.pad
                topPadding: 4
                role: "headlineSmall"
                color: M3.surfaceContent
                text: i18nd("kernora-ui", "Uninstall this app?")
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }

            Item {
                x: card.pad
                width: card.width - 2 * card.pad
                height: 16 + snippet.height + (message.visible ? 16 + message.implicitHeight : 0) + 24

                Item {
                    id: snippet
                    y: 16
                    width: parent.width
                    height: Math.max(64, label.implicitHeight)

                    Kirigami.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 40
                        height: 40
                        source: dialog.appIcon
                        roundToIconSize: false
                        animated: false
                    }

                    MText {
                        id: label
                        x: 52
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 52
                        role: "titleMedium"
                        color: M3.surfaceContent
                        text: dialog.appName
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                MText {
                    id: message
                    y: snippet.y + snippet.height + 16
                    width: parent.width
                    visible: dialog.alsoRemoved.length > 0
                    role: "bodyMedium"
                    color: M3.surfaceVariantContent
                    text: visible ? i18nd("kernora-ui", "This also uninstalls %1.", dialog.alsoRemoved.join(", ")) : ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                }
            }

            Item {
                width: card.width
                height: 4 + buttons.height

                Row {
                    id: buttons
                    anchors.right: parent.right
                    anchors.rightMargin: card.pad
                    y: 4
                    spacing: 8

                    DialogButton {
                        text: i18nd("kernora-ui", "Cancel")
                        filled: false
                        onClicked: dialog.close(false)
                    }

                    DialogButton {
                        text: i18nd("kernora-ui", "Uninstall")
                        filled: true
                        onClicked: dialog.close(true)
                    }
                }
            }
        }
    }

    component DialogButton: Item {
        id: button

        property string text
        property bool filled: false

        signal clicked()

        implicitWidth: Math.max(48, caption.implicitWidth + 32)
        implicitHeight: 48
        activeFocusOnTab: true

        Keys.onReturnPressed: button.clicked()
        Keys.onEnterPressed: button.clicked()
        Keys.onSpacePressed: button.clicked()

        Rectangle {
            id: shape
            y: 4
            width: parent.width
            height: 40
            radius: height / 2
            antialiasing: true
            color: button.filled ? M3.primary : "transparent"
            border.width: button.filled ? 0 : 1
            border.color: M3.outlineVariant

            MStateLayer {
                radius: shape.radius
                color: button.filled ? M3.primaryContent : M3.primary
                hovered: mouse.containsMouse
                pressed: mouse.pressed
                focused: button.activeFocus
                pressPoint: Qt.point(mouse.mouseX, mouse.mouseY - shape.y)
            }

            MText {
                id: caption
                anchors.centerIn: parent
                role: "labelLarge"
                color: button.filled ? M3.primaryContent : M3.primary
                text: button.text
            }
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    ParallelAnimation {
        id: enter

        NumberAnimation {
            target: card
            property: "opacity"
            to: 1
            duration: dialog.motionMs(400)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.1, 0.7, 0.1, 1, 1, 1]
        }
        NumberAnimation {
            target: card
            property: "scale"
            to: 1
            duration: dialog.motionMs(400)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.1, 0.7, 0.1, 1, 1, 1]
        }
        NumberAnimation {
            target: scrim
            property: "opacity"
            to: 0.6
            duration: dialog.motionMs(400)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.1, 0.7, 0.1, 1, 1, 1]
        }
    }

    ParallelAnimation {
        id: exit

        NumberAnimation {
            target: card
            property: "opacity"
            to: 0
            duration: dialog.motionMs(150)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.3, 0, 0.8, 0.2, 1, 1]
        }
        NumberAnimation {
            target: scrim
            property: "opacity"
            to: 0
            duration: dialog.motionMs(150)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.3, 0, 0.8, 0.2, 1, 1]
        }
    }
}
