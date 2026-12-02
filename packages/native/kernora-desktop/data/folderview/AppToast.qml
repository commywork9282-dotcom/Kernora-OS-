/*
    SPDX-FileCopyrightText: 2020-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import org.kernora.m3

Item {
    id: toast

    property bool shown: false

    anchors.fill: parent
    z: 1001

    function motionMs(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function show(text: string): void {
        hide.stop();
        message.text = text;
        toast.shown = true;
        box.visible = true;
        box.scale = 0.9;
        box.opacity = 0;
        message.opacity = 0;
        appear.restart();
        timeout.restart();
    }

    Timer {
        id: timeout
        interval: 3500
        onTriggered: {
            appear.stop();
            toast.shown = false;
            hide.restart();
        }
    }

    Rectangle {
        id: box

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 48
        width: Math.min(300, toast.width - 32, message.implicitWidth + 32)
        height: message.height + 24
        radius: 28
        color: M3.surfaceContainer
        antialiasing: true
        visible: false
        transformOrigin: Item.Center

        MText {
            id: message
            x: 16
            y: 12
            width: box.width - 32
            role: "bodyMedium"
            color: M3.surfaceContent
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            horizontalAlignment: lineCount > 1 ? Text.AlignLeft : Text.AlignHCenter
        }
    }

    ParallelAnimation {
        id: appear

        NumberAnimation {
            target: box
            property: "scale"
            to: 1
            duration: toast.motionMs(333)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0, 0, 0, 1, 1, 1]
        }
        NumberAnimation {
            target: box
            property: "opacity"
            to: 1
            duration: toast.motionMs(66)
        }
        SequentialAnimation {
            PauseAnimation {
                duration: toast.motionMs(50)
            }
            NumberAnimation {
                target: message
                property: "opacity"
                to: 1
                duration: toast.motionMs(283)
            }
        }
    }

    SequentialAnimation {
        id: hide

        ParallelAnimation {
            NumberAnimation {
                target: box
                property: "scale"
                to: 0.9
                duration: toast.motionMs(250)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.3, 0, 1, 1, 1, 1]
            }
            NumberAnimation {
                target: message
                property: "opacity"
                to: 0
                duration: toast.motionMs(166)
            }
            SequentialAnimation {
                PauseAnimation {
                    duration: toast.motionMs(150)
                }
                NumberAnimation {
                    target: box
                    property: "opacity"
                    to: 0
                    duration: toast.motionMs(100)
                }
            }
        }
        ScriptAction {
            script: box.visible = false
        }
    }
}
