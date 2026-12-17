/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: field

    property string label
    property bool hidden: false
    property alias text: input.text

    signal accepted()

    implicitHeight: 64

    function focusInput(): void {
        input.forceActiveFocus();
    }

    Rectangle {
        y: 8
        width: parent.width
        height: 56
        radius: 4
        color: "transparent"
        border.width: input.activeFocus ? 2 : 1
        border.color: input.activeFocus ? M3.primary : M3.outline

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.IBeamCursor
            onPressed: mouse => {
                input.forceActiveFocus();
                mouse.accepted = false;
            }
        }
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            font: M3.brandBodyLarge
            color: M3.surfaceContent
            selectionColor: M3.primary
            selectedTextColor: M3.primaryContent
            selectByMouse: true
            echoMode: field.hidden ? TextInput.Password : TextInput.Normal
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            Accessible.name: field.label
            onAccepted: field.accepted()
        }
    }

    Rectangle {
        readonly property bool raised: input.activeFocus || input.text.length > 0
        x: raised ? 12 : 16
        y: raised ? 0 : 8 + 28 - height / 2
        width: caption.implicitWidth + (raised ? 8 : 0)
        height: caption.height
        color: M3.surfaceBright

        Behavior on y {
            NumberAnimation {
                duration: Math.round(150 * M3.motionScale)
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }

        MText {
            id: caption
            anchors.horizontalCenter: parent.horizontalCenter
            role: parent.raised ? "brandBodySmall" : "brandBodyLarge"
            color: input.activeFocus ? M3.primary : M3.surfaceVariantContent
            text: field.label
        }
    }
}
