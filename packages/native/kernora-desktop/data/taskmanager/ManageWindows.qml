/*
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

import org.kde.kirigami as Kirigami
import org.kde.pipewire as PipeWire
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.taskmanager as TaskManager
import org.kde.plasma.private.taskmanager as TaskManagerApplet

import org.kernora.m3

Item {
    id: root

    required property TaskManagerApplet.Backend backend
    required property Item visualParent

    readonly property var atm: TaskManager.AbstractTasksModel
    readonly property real dp: M3.scale
    readonly property real cellWidth: 204 * dp
    readonly property real cellHeight: 127.5 * dp
    readonly property real margin: 16 * dp
    readonly property real edge: 8 * dp
    property var windows: []
    readonly property int columns: Math.min(3, windows.length)
    readonly property int rows: Math.ceil(windows.length / 3)
    readonly property real menuWidth: columns * (cellWidth + margin) + margin
    readonly property real menuHeight: Math.min(2, rows) * (cellHeight + margin) + margin
    readonly property real contentHeight: rows * (cellHeight + margin) + margin

    property real shown: 0
    property real menuAlpha: 0
    property real iconsAlpha: 0
    property int readyCount: 0
    property bool waiting: false
    property bool closing: false
    property bool finished: false

    visible: false

    function collect(): var {
        const list = [];
        const index = visualParent.modelIndex();
        const add = item => {
            const ids = tasksModel.data(item, atm.WinIdList) || [];
            const geometry = tasksModel.data(item, atm.Geometry);
            for (const id of ids) {
                list.push({ winId: id, geometry: geometry });
            }
        };
        if (tasksModel.data(index, atm.IsGroupParent)) {
            const count = tasksModel.rowCount(index);
            for (let row = 0; row < count; ++row) {
                add(tasksModel.index(row, 0, index));
            }
        } else {
            add(index);
        }
        return list;
    }

    function show(): void {
        windows = collect();
        if (windows.length === 0) {
            finish();
            return;
        }
        const screenRect = Plasmoid.containment ? Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 1280, 800);
        window.area = screenRect;
        const task = backend.globalRect(visualParent);
        const bar = visualParent.Window.window;
        const panel = bar ? Qt.rect(bar.x, bar.y, bar.width, bar.height) : task;
        const right = screenRect.x + screenRect.width;
        const bottom = screenRect.y + screenRect.height;
        let x = Math.min(task.x, right - menuWidth - edge);
        let y = panel.y - edge - menuHeight;
        if (Plasmoid.location === PlasmaCore.Types.TopEdge) {
            y = panel.y + panel.height + edge;
        } else if (Plasmoid.location === PlasmaCore.Types.LeftEdge) {
            x = panel.x + panel.width + edge;
            y = Math.min(task.y, bottom - menuHeight - edge);
        } else if (Plasmoid.location === PlasmaCore.Types.RightEdge) {
            x = panel.x - edge - menuWidth;
            y = Math.min(task.y, bottom - menuHeight - edge);
        }
        menu.x = Math.round(x - screenRect.x);
        menu.y = Math.round(y - screenRect.y);
        waiting = true;
        window.visible = true;
        thumbnailGuard.restart();
    }

    function begin(): void {
        if (!waiting) {
            return;
        }
        waiting = false;
        thumbnailGuard.stop();
        window.requestActivate();
        keys.forceActiveFocus();
        bounds.from = 0;
        bounds.to = 1;
        fade.from = 0;
        fade.to = 1;
        iconFade.from = 0;
        iconFade.to = 1;
        appear.restart();
    }

    function dismiss(): void {
        if (closing) {
            return;
        }
        if (waiting) {
            finish();
            return;
        }
        closing = true;
        appear.stop();
        bounds.from = shown;
        bounds.to = 0;
        fade.from = menuAlpha;
        fade.to = 0;
        iconFade.from = iconsAlpha;
        iconFade.to = 0;
        appear.restart();
    }

    function pick(winId: var): void {
        dismiss();
        const index = visualParent ? visualParent.modelIndex() : null;
        if (!index) {
            return;
        }
        const matches = item => (tasksModel.data(item, atm.WinIdList) || []).some(id => String(id) === String(winId));
        if (tasksModel.data(index, atm.IsGroupParent)) {
            const count = tasksModel.rowCount(index);
            for (let row = 0; row < count; ++row) {
                const child = tasksModel.index(row, 0, index);
                if (matches(child)) {
                    tasksModel.requestActivate(child);
                    return;
                }
            }
        } else if (matches(index)) {
            tasksModel.requestActivate(index);
        }
    }

    function finish(): void {
        if (finished) {
            return;
        }
        finished = true;
        window.visible = false;
        root.destroy();
    }

    Timer {
        id: thumbnailGuard
        interval: 300
        onTriggered: root.begin()
    }

    ParallelAnimation {
        id: appear

        readonly property int boundsMs: Math.max(1, Math.round(200 * M3.motionScale))
        readonly property int alphaMs: Math.max(1, Math.round(100 * M3.motionScale))
        readonly property int delayMs: Math.round(50 * M3.motionScale)

        NumberAnimation { id: bounds; target: root; property: "shown"; duration: appear.boundsMs; easing.type: Easing.InOutSine }
        NumberAnimation { id: fade; target: root; property: "menuAlpha"; duration: appear.alphaMs; easing.type: Easing.InOutSine }
        SequentialAnimation {
            PauseAnimation { duration: appear.delayMs }
            NumberAnimation { id: iconFade; target: root; property: "iconsAlpha"; duration: appear.alphaMs; easing.type: Easing.InOutSine }
        }

        onFinished: {
            if (root.closing) {
                root.finish();
            }
        }
    }

    PlasmaCore.Dialog {
        id: window

        property rect area: Qt.rect(0, 0, 1280, 800)

        type: PlasmaCore.Dialog.AppletPopup
        location: PlasmaCore.Types.Floating
        backgroundHints: PlasmaCore.Dialog.NoBackground
        hideOnWindowDeactivate: !root.waiting && !root.closing
        flags: Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint
        visible: false

        x: area.x
        y: area.y

        onVisibleChanged: {
            if (!visible) {
                root.finish();
            }
        }

        mainItem: Item {
            width: window.area.width
            height: window.area.height

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onPressed: root.dismiss()
            }

            Item {
                id: keys

                focus: true
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) {
                        root.dismiss();
                        event.accepted = true;
                    }
                }
            }

            Kirigami.ShadowedRectangle {
                id: menu

                width: root.menuWidth
                height: root.menuHeight
                radius: 26 * root.dp
                color: M3.surfaceBright
                opacity: root.menuAlpha
                scale: 0.8 + 0.2 * root.shown
                shadow.size: 4 * root.dp
                shadow.yOffset: root.dp
                shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.2)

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

                            readonly property size source: stream.ready && stream.streamSize.width > 0
                                ? stream.streamSize
                                : Qt.size(modelData.geometry ? modelData.geometry.width : 0, modelData.geometry ? modelData.geometry.height : 0)
                            readonly property real aspect: source.width > 0 && source.height > 0
                                ? source.width / source.height
                                : root.cellWidth / root.cellHeight
                            readonly property bool wide: aspect > root.cellWidth / root.cellHeight

                            x: root.margin + (index % 3) * (root.cellWidth + root.margin)
                            y: root.margin + Math.floor(index / 3) * (root.cellHeight + root.margin)
                            width: root.cellWidth
                            height: root.cellHeight
                            opacity: root.iconsAlpha
                            scale: 0.8 + 0.2 * root.shown

                            Item {
                                id: picture

                                anchors.fill: parent
                                clip: true
                                layer.enabled: true
                                layer.effect: MultiEffect {
                                    maskEnabled: true
                                    maskSource: shape
                                    maskThresholdMin: 0.5
                                    maskSpreadAtMin: 1
                                    autoPaddingEnabled: false
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    color: M3.surfaceContainerHighest
                                    visible: !stream.ready
                                }

                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    width: Math.round(48 * root.dp)
                                    height: width
                                    source: root.visualParent ? root.visualParent.model.decoration : ""
                                    visible: !stream.ready
                                    animated: false
                                }

                                PipeWire.PipeWireSourceItem {
                                    id: stream

                                    property bool counted: false

                                    anchors.centerIn: parent
                                    width: cell.wide ? root.cellHeight * cell.aspect : root.cellWidth
                                    height: cell.wide ? root.cellHeight : root.cellWidth / cell.aspect
                                    allowDmaBuf: false
                                    nodeId: request.nodeId

                                    onReadyChanged: {
                                        if (ready && !counted) {
                                            counted = true;
                                            root.readyCount += 1;
                                            if (root.readyCount >= root.windows.length) {
                                                root.begin();
                                            }
                                        }
                                    }

                                    TaskManager.ScreencastingRequest {
                                        id: request
                                        uuid: String(cell.modelData.winId)
                                    }
                                }
                            }

                            Rectangle {
                                id: shape

                                anchors.fill: parent
                                radius: 16 * root.dp
                                visible: false
                                layer.enabled: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: root.pick(cell.modelData.winId)
                            }
                        }
                    }
                }
            }
        }
    }
}
