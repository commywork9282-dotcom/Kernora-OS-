/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3

FocusScope {
    id: sheet

    property bool opened: false
    default property alias content: holder.data
    property real progress: opened ? 1 : 0
    property real dragOffset: 0

    function close(): void {
        opened = false;
    }

    visible: progress > 0
    z: 50
    focus: opened
    Keys.onEscapePressed: close()

    Behavior on progress {
        NumberAnimation {
            duration: sheet.opened ? M3.durationLong1 : M3.durationShort4
            easing.type: Easing.Bezier
            easing.bezierCurve: sheet.opened ? M3.easingEmphasizedDecelerate : M3.easingEmphasizedAccelerate
        }
    }

    Rectangle {
        anchors.fill: parent
        color: M3.scrim
        opacity: 0.32 * sheet.progress

        MouseArea {
            anchors.fill: parent
            onClicked: sheet.close()
        }
    }

    Rectangle {
        id: panel
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(640, sheet.width)
        height: 48 + holder.height
        y: sheet.height - height * sheet.progress + sheet.dragOffset
        color: M3.surfaceContainerHigh
        topLeftRadius: 28
        topRightRadius: 28

        MouseArea {
            anchors.fill: parent
        }

        Item {
            width: parent.width
            height: 48

            Rectangle {
                anchors.centerIn: parent
                width: 32
                height: 4
                radius: 2
                color: M3.surfaceVariantContent
                opacity: 0.4
            }
            DragHandler {
                target: null
                xAxis.enabled: false
                onTranslationChanged: sheet.dragOffset = Math.max(0, translation.y)
                onActiveChanged: {
                    if (!active) {
                        if (sheet.dragOffset > panel.height / 3) {
                            sheet.close();
                        }
                        sheet.dragOffset = 0;
                    }
                }
            }
        }

        Item {
            id: holder
            y: 48
            width: parent.width
            height: childrenRect.height
        }
    }
}
