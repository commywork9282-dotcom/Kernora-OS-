// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0

import QtQuick
import QtQuick.Window
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWin
import org.kernora.m3

Window {
    id: root

    required property var windows
    required property QtObject controller
    required property rect frame

    property real shown: 0
    property real iconsShown: 0
    property real menuAlpha: 0
    property real iconsAlpha: 0
    property bool closing: false
    property bool waiting: false

    readonly property int room: 16
    readonly property real cellWidth: 204
    readonly property real cellHeight: 127.5
    readonly property real margin: 16
    readonly property int columns: Math.min(3, windows.length)
    readonly property int rows: Math.ceil(windows.length / 3)
    readonly property real contentHeight: rows * (cellHeight + margin) + margin
    readonly property real menuWidth: columns * (cellWidth + margin) + margin
    readonly property real menuHeight: Math.min(2, rows) * (cellHeight + margin) + margin
    readonly property real menuScale: 0.8 + 0.2 * shown
    readonly property real iconScale: 0.8 + 0.2 * iconsShown

    function open() {
        root.waiting = true;
        root.show();
        mapGuard.restart();
    }

    function begin() {
        if (!root.waiting) {
            return;
        }
        root.waiting = false;
        mapGuard.stop();
        bounds.from = 0;
        bounds.to = 1;
        fade.from = 0;
        fade.to = 1;
        iconFade.from = 0;
        iconFade.to = 1;
        appear.restart();
    }

    function dismiss() {
        if (root.closing) {
            return;
        }
        root.closing = true;
        root.waiting = false;
        mapGuard.stop();
        appear.stop();
        bounds.from = root.shown;
        bounds.to = 0;
        fade.from = root.menuAlpha;
        fade.to = 0;
        iconFade.from = root.iconsAlpha;
        iconFade.to = 0;
        appear.restart();
    }

    function pick(w) {
        root.dismiss();
        Qt.callLater(() => {
            if (!w || w.deleted) {
                return;
            }
            if (w.minimized) {
                w.minimized = false;
            }
            KWin.Workspace.activeWindow = w;
        });
    }

    flags: Qt.Popup | Qt.FramelessWindowHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    x: Math.round(frame.x) - room
    y: Math.round(frame.y) - room
    width: menuWidth + room * 2
    height: menuHeight + room * 2

    onFrameSwapped: root.begin()
    onClosing: close => {
        close.accepted = false;
        root.dismiss();
    }

    Timer {
        id: mapGuard
        interval: 400
        onTriggered: root.begin()
    }

    ParallelAnimation {
        id: appear
        readonly property int boundsMs: Math.max(1, Math.round(200 * M3.motionScale))
        readonly property int alphaMs: Math.max(1, Math.round(100 * M3.motionScale))
        readonly property int delayMs: Math.round(50 * M3.motionScale)
        NumberAnimation { id: bounds; target: root; property: "shown"; duration: appear.boundsMs; easing.type: Easing.InOutSine }
        NumberAnimation { target: root; property: "iconsShown"; from: bounds.from; to: bounds.to; duration: appear.boundsMs; easing.type: Easing.InOutSine }
        NumberAnimation { id: fade; target: root; property: "menuAlpha"; duration: appear.alphaMs; easing.type: Easing.InOutSine }
        SequentialAnimation {
            PauseAnimation { duration: appear.delayMs }
            NumberAnimation { id: iconFade; target: root; property: "iconsAlpha"; duration: appear.alphaMs; easing.type: Easing.InOutSine }
        }
        onFinished: {
            if (root.closing) {
                root.controller.finishManage();
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: root.dismiss()
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: root.dismiss()
    }

    Kirigami.ShadowedRectangle {
        id: menu
        x: root.room
        y: root.room
        width: root.menuWidth
        height: root.menuHeight
        radius: 26
        color: M3.surface
        opacity: root.menuAlpha
        shadow.size: 4
        shadow.yOffset: 1
        shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.2)
        transform: Scale {
            origin.x: 0
            origin.y: 0
            xScale: root.menuScale
            yScale: root.menuScale
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Flickable {
            anchors.fill: parent
            contentWidth: width
            contentHeight: root.contentHeight
            interactive: root.rows > 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Repeater {
                model: root.windows

                Item {
                    id: cell
                    required property var modelData
                    required property int index
                    readonly property real aspect: modelData && modelData.height > 0 ? modelData.width / modelData.height : root.cellWidth / root.cellHeight
                    x: root.margin + (index % 3) * (root.cellWidth + root.margin)
                    y: root.margin + Math.floor(index / 3) * (root.cellHeight + root.margin)
                    width: root.cellWidth
                    height: root.cellHeight
                    opacity: root.iconsAlpha
                    scale: root.iconScale

                    Item {
                        id: picture
                        anchors.fill: parent
                        clip: true
                        visible: false
                        layer.enabled: true

                        KWin.WindowThumbnail {
                            anchors.centerIn: parent
                            wId: cell.modelData ? cell.modelData.internalId : ""
                            width: cell.aspect > root.cellWidth / root.cellHeight ? root.cellHeight * cell.aspect : root.cellWidth
                            height: cell.aspect > root.cellWidth / root.cellHeight ? root.cellHeight : root.cellWidth / cell.aspect
                        }
                    }

                    Rectangle {
                        id: shape
                        anchors.fill: parent
                        radius: 16
                        visible: false
                        layer.enabled: true
                    }

                    MultiEffect {
                        anchors.fill: parent
                        source: picture
                        maskEnabled: true
                        maskSource: shape
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1
                        autoPaddingEnabled: false
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.pick(cell.modelData)
                    }
                }
            }
        }
    }
}
